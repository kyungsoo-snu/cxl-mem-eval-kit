#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

typedef enum {
    PATTERN_SEQREAD = 0,
    PATTERN_SEQWRITE = 1,
    PATTERN_RANDREAD = 2,
} pattern_t;

typedef struct {
    int tid;
    int cpu;
    pattern_t pattern;
    uint8_t *base;
    size_t bytes;
    size_t stride;
    size_t iters;
    uint64_t elapsed_ns;
    uint64_t ops;
    volatile uint64_t sink;
} worker_arg_t;

static inline uint64_t nsec_now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        perror("clock_gettime");
        exit(1);
    }
    return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
}

static void pin_cpu(int cpu) {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof(set), &set) != 0) {
        perror("sched_setaffinity");
        exit(1);
    }
}

static void *map_region(const char *mode, const char *path, size_t bytes) {
    if (!strcmp(mode, "dram")) {
        void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) {
            perror("mmap dram");
            exit(1);
        }
        memset(p, 0, bytes);
        return p;
    }

    if (!strcmp(mode, "dax")) {
        if (!path) {
            fprintf(stderr, "--path required for dax mode\n");
            exit(1);
        }
        int fd = open(path, O_RDWR | O_SYNC);
        if (fd < 0) {
            perror("open dax");
            exit(1);
        }
        void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (p == MAP_FAILED) {
            perror("mmap dax");
            exit(1);
        }
        return p;
    }

    fprintf(stderr, "unknown mode: %s\n", mode);
    exit(1);
}

static void unmap_region(void *p, size_t bytes) {
    if (munmap(p, bytes) != 0) {
        perror("munmap");
    }
}

static uint64_t *build_rand_index(size_t n, unsigned seed) {
    uint64_t *idx = malloc(n * sizeof(uint64_t));
    if (!idx) {
        perror("malloc rand idx");
        exit(1);
    }
    for (size_t i = 0; i < n; i++) idx[i] = i;

    srand(seed);
    for (size_t i = n - 1; i > 0; --i) {
        size_t j = (size_t)(rand() % (i + 1));
        uint64_t t = idx[i];
        idx[i] = idx[j];
        idx[j] = t;
    }
    return idx;
}

static void *worker_main(void *arg_) {
    worker_arg_t *arg = (worker_arg_t *)arg_;
    pin_cpu(arg->cpu);

    const size_t step = arg->stride;
    const size_t nslots = arg->bytes / step;
    volatile uint64_t local_sink = 0;

    uint64_t *rand_idx = NULL;
    if (arg->pattern == PATTERN_RANDREAD) {
        rand_idx = build_rand_index(nslots, 1234 + arg->tid);
    }

    uint64_t t0 = nsec_now();

    if (arg->pattern == PATTERN_SEQREAD) {
        for (size_t r = 0; r < arg->iters; r++) {
            for (size_t i = 0; i < nslots; i++) {
                volatile uint64_t *p = (volatile uint64_t *)(arg->base + i * step);
                local_sink += *p;
            }
        }
        arg->ops = nslots * arg->iters;
    } else if (arg->pattern == PATTERN_SEQWRITE) {
        for (size_t r = 0; r < arg->iters; r++) {
            for (size_t i = 0; i < nslots; i++) {
                volatile uint64_t *p = (volatile uint64_t *)(arg->base + i * step);
                *p = (uint64_t)(i + r + arg->tid);
            }
        }
        arg->ops = nslots * arg->iters;
    } else if (arg->pattern == PATTERN_RANDREAD) {
        for (size_t r = 0; r < arg->iters; r++) {
            for (size_t i = 0; i < nslots; i++) {
                size_t pos = (size_t)rand_idx[i];
                volatile uint64_t *p = (volatile uint64_t *)(arg->base + pos * step);
                local_sink += *p;
            }
        }
        arg->ops = nslots * arg->iters;
    } else {
        fprintf(stderr, "invalid pattern\n");
        exit(1);
    }

    uint64_t t1 = nsec_now();
    arg->elapsed_ns = t1 - t0;
    arg->sink = local_sink;

    free(rand_idx);
    return NULL;
}

static pattern_t parse_pattern(const char *s) {
    if (!strcmp(s, "seqread")) return PATTERN_SEQREAD;
    if (!strcmp(s, "seqwrite")) return PATTERN_SEQWRITE;
    if (!strcmp(s, "randread")) return PATTERN_RANDREAD;

    fprintf(stderr, "unknown pattern: %s\n", s);
    exit(1);
}

static const char *pattern_name(pattern_t p) {
    switch (p) {
        case PATTERN_SEQREAD: return "seqread";
        case PATTERN_SEQWRITE: return "seqwrite";
        case PATTERN_RANDREAD: return "randread";
        default: return "unknown";
    }
}

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n"
        "  %s --mode dram|dax --pattern seqread|seqwrite|randread \\\n"
        "     --size-mb N --workers W [--path /dev/dax0.0] [--cpu-base 0] \\\n"
        "     [--stride 64] [--iters 1]\n",
        prog);
}

int main(int argc, char **argv) {
    const char *mode = NULL;
    const char *path = NULL;
    const char *pattern_str = NULL;
    size_t size_mb = 0;
    int workers = 0;
    int cpu_base = 0;
    size_t stride = 64;
    size_t iters = 1;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
        else if (!strcmp(argv[i], "--path") && i + 1 < argc) path = argv[++i];
        else if (!strcmp(argv[i], "--pattern") && i + 1 < argc) pattern_str = argv[++i];
        else if (!strcmp(argv[i], "--size-mb") && i + 1 < argc) size_mb = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--workers") && i + 1 < argc) workers = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cpu-base") && i + 1 < argc) cpu_base = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--stride") && i + 1 < argc) stride = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--iters") && i + 1 < argc) iters = strtoull(argv[++i], NULL, 10);
        else {
            usage(argv[0]);
            return 1;
        }
    }

    if (!mode || !pattern_str || size_mb == 0 || workers <= 0) {
        usage(argv[0]);
        return 1;
    }

    if (stride < sizeof(uint64_t)) {
        fprintf(stderr, "stride must be >= %zu\n", sizeof(uint64_t));
        return 1;
    }

    pattern_t pattern = parse_pattern(pattern_str);
    size_t total_bytes = size_mb * 1024ull * 1024ull;

    if (total_bytes / workers < stride * 16) {
        fprintf(stderr, "per-worker region too small\n");
        return 1;
    }

    void *region = map_region(mode, path, total_bytes);

    pthread_t *ths = calloc((size_t)workers, sizeof(*ths));
    worker_arg_t *args = calloc((size_t)workers, sizeof(*args));
    if (!ths || !args) {
        perror("calloc");
        return 1;
    }

    size_t per_worker_bytes = total_bytes / (size_t)workers;
    per_worker_bytes = (per_worker_bytes / stride) * stride;

    uint64_t global_t0 = nsec_now();

    for (int t = 0; t < workers; t++) {
        args[t].tid = t;
        args[t].cpu = cpu_base + t;
        args[t].pattern = pattern;
        args[t].base = (uint8_t *)region + ((size_t)t * per_worker_bytes);
        args[t].bytes = per_worker_bytes;
        args[t].stride = stride;
        args[t].iters = iters;
        args[t].elapsed_ns = 0;
        args[t].ops = 0;
        args[t].sink = 0;

        int rc = pthread_create(&ths[t], NULL, worker_main, &args[t]);
        if (rc != 0) {
            errno = rc;
            perror("pthread_create");
            return 1;
        }
    }

    for (int t = 0; t < workers; t++) {
        int rc = pthread_join(ths[t], NULL);
        if (rc != 0) {
            errno = rc;
            perror("pthread_join");
            return 1;
        }
    }

    uint64_t global_t1 = nsec_now();

    uint64_t total_ops = 0;
    uint64_t max_elapsed_ns = 0;
    double sum_worker_latency_ns = 0.0;
    volatile uint64_t sink_sum = 0;

    for (int t = 0; t < workers; t++) {
        total_ops += args[t].ops;
        if (args[t].elapsed_ns > max_elapsed_ns) max_elapsed_ns = args[t].elapsed_ns;
        if (args[t].ops > 0) {
            sum_worker_latency_ns += (double)args[t].elapsed_ns / (double)args[t].ops;
        }
        sink_sum += args[t].sink;
    }

    double wall_sec = (double)(global_t1 - global_t0) / 1e9;
    double agg_ops_per_sec = (double)total_ops / wall_sec;
    double avg_access_ns = (double)max_elapsed_ns / (double)total_ops * (double)workers;
    double avg_worker_access_ns = sum_worker_latency_ns / (double)workers;

    double total_bytes_moved;
    if (pattern == PATTERN_SEQREAD || pattern == PATTERN_SEQWRITE || pattern == PATTERN_RANDREAD) {
        total_bytes_moved = (double)total_ops * 8.0;
    } else {
        total_bytes_moved = 0.0;
    }
    double agg_bw_MBps = total_bytes_moved / wall_sec / (1024.0 * 1024.0);

    printf("{");
    printf("\"bench\":\"contention\",");
    printf("\"mode\":\"%s\",", mode);
    if (path) printf("\"path\":\"%s\",", path);
    printf("\"pattern\":\"%s\",", pattern_name(pattern));
    printf("\"workers\":%d,", workers);
    printf("\"cpu_base\":%d,", cpu_base);
    printf("\"size_mb\":%zu,", size_mb);
    printf("\"per_worker_mb\":%.2f,", (double)per_worker_bytes / (1024.0 * 1024.0));
    printf("\"stride_bytes\":%zu,", stride);
    printf("\"iters\":%zu,", iters);
    printf("\"wall_ns\":%" PRIu64 ",", (uint64_t)(global_t1 - global_t0));
    printf("\"total_ops\":%" PRIu64 ",", total_ops);
    printf("\"agg_ops_per_sec\":%.2f,", agg_ops_per_sec);
    printf("\"agg_bw_MBps\":%.2f,", agg_bw_MBps);
    printf("\"avg_access_ns\":%.2f,", avg_access_ns);
    printf("\"avg_worker_access_ns\":%.2f,", avg_worker_access_ns);

    printf("\"workers_detail\":[");
    for (int t = 0; t < workers; t++) {
        double worker_access_ns = (args[t].ops > 0)
            ? (double)args[t].elapsed_ns / (double)args[t].ops
            : 0.0;
        printf("{");
        printf("\"tid\":%d,", args[t].tid);
        printf("\"cpu\":%d,", args[t].cpu);
        printf("\"ops\":%" PRIu64 ",", args[t].ops);
        printf("\"elapsed_ns\":%" PRIu64 ",", args[t].elapsed_ns);
        printf("\"access_ns\":%.2f", worker_access_ns);
        printf("}");
        if (t + 1 != workers) printf(",");
    }
    printf("],");

    printf("\"sink_sum\":%" PRIu64, sink_sum);
    printf("}\n");

    free(ths);
    free(args);
    unmap_region(region, total_bytes);
    return 0;
}
