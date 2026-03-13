#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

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
    if (munmap(p, bytes) != 0) perror("munmap");
}

static void shuffle(size_t *a, size_t n, unsigned seed) {
    srand(seed);
    for (size_t i = n - 1; i > 0; --i) {
        size_t j = (size_t)(rand() % (i + 1));
        size_t t = a[i];
        a[i] = a[j];
        a[j] = t;
    }
}

static double pointer_chase_ns(void *base, size_t bytes, size_t stride, int warmup_rounds) {
    size_t n = bytes / stride;
    size_t *perm = malloc(n * sizeof(*perm));
    if (!perm) {
        perror("malloc");
        exit(1);
    }

    for (size_t i = 0; i < n; i++) perm[i] = i;
    shuffle(perm, n, 12345);

    uint64_t *buf = (uint64_t *)base;
    for (size_t i = 0; i < n; i++) {
        size_t cur = perm[i];
        size_t nxt = perm[(i + 1) % n];
        size_t cur_q = (cur * stride) / sizeof(uint64_t);
        size_t nxt_q = (nxt * stride) / sizeof(uint64_t);
        buf[cur_q] = (uint64_t)nxt_q;
    }

    volatile uint64_t pos = 0;
    for (int r = 0; r < warmup_rounds; r++) {
        for (size_t i = 0; i < n; i++) pos = buf[pos];
    }

    uint64_t t0 = nsec_now();
    for (size_t i = 0; i < n; i++) pos = buf[pos];
    uint64_t t1 = nsec_now();

    free(perm);
    return (double)(t1 - t0) / (double)n;
}

static double stride_read_ns(void *base, size_t bytes, size_t stride, int repeat) {
    volatile uint64_t sink = 0;
    uint64_t *buf = (uint64_t *)base;
    size_t step = stride / sizeof(uint64_t);
    size_t n = bytes / stride;

    uint64_t t0 = nsec_now();
    for (int r = 0; r < repeat; r++) {
        for (size_t i = 0; i < n; i++) sink += buf[i * step];
    }
    uint64_t t1 = nsec_now();

    return (double)(t1 - t0) / ((double)n * repeat);
}

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s --mode dram|dax --size-mb N [--path /dev/dax0.0] [--cpu 0]\n",
        prog);
}

int main(int argc, char **argv) {
    const char *mode = NULL;
    const char *path = NULL;
    size_t size_mb = 0;
    int cpu = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
        else if (!strcmp(argv[i], "--path") && i + 1 < argc) path = argv[++i];
        else if (!strcmp(argv[i], "--size-mb") && i + 1 < argc) size_mb = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu = atoi(argv[++i]);
        else {
            usage(argv[0]);
            return 1;
        }
    }

    if (!mode || size_mb == 0) {
        usage(argv[0]);
        return 1;
    }

    pin_cpu(cpu);
    size_t bytes = size_mb * 1024ull * 1024ull;
    void *region = map_region(mode, path, bytes);

    double pc64 = pointer_chase_ns(region, bytes, 64, 2);
    double pc256 = pointer_chase_ns(region, bytes, 256, 2);
    double s64 = stride_read_ns(region, bytes, 64, 8);
    double s4k = stride_read_ns(region, bytes, 4096, 8);
    double s2m = stride_read_ns(region, bytes, 2 * 1024 * 1024, 8);

    printf("{");
    printf("\"bench\":\"latency\",");
    printf("\"mode\":\"%s\",", mode);
    if (path) printf("\"path\":\"%s\",", path);
    printf("\"cpu\":%d,", cpu);
    printf("\"size_mb\":%zu,", size_mb);
    printf("\"pointer_chase_64B_ns\":%.2f,", pc64);
    printf("\"pointer_chase_256B_ns\":%.2f,", pc256);
    printf("\"stride_read_64B_ns\":%.2f,", s64);
    printf("\"stride_read_4KB_ns\":%.2f,", s4k);
    printf("\"stride_read_2MB_ns\":%.2f", s2m);
    printf("}\n");

    unmap_region(region, bytes);
    return 0;
}
