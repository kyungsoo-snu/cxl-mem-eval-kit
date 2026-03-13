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

static void *map_region(const char *mode, const char *path, size_t bytes, uint64_t *open_ns, uint64_t *mmap_ns) {
    if (!strcmp(mode, "dram")) {
        *open_ns = 0;
        uint64_t t0 = nsec_now();
        void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        uint64_t t1 = nsec_now();
        if (p == MAP_FAILED) {
            perror("mmap dram");
            exit(1);
        }
        *mmap_ns = t1 - t0;
        return p;
    }

    if (!strcmp(mode, "dax")) {
        if (!path) {
            fprintf(stderr, "--path required for dax mode\n");
            exit(1);
        }

        uint64_t t0 = nsec_now();
        int fd = open(path, O_RDWR | O_SYNC);
        uint64_t t1 = nsec_now();
        if (fd < 0) {
            perror("open dax");
            exit(1);
        }

        uint64_t t2 = nsec_now();
        void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        uint64_t t3 = nsec_now();
        close(fd);

        if (p == MAP_FAILED) {
            perror("mmap dax");
            exit(1);
        }

        *open_ns = t1 - t0;
        *mmap_ns = t3 - t2;
        return p;
    }

    fprintf(stderr, "unknown mode: %s\n", mode);
    exit(1);
}

static uint64_t touch_region(void *base, size_t bytes, size_t stride) {
    volatile char *p = (volatile char *)base;
    uint64_t t0 = nsec_now();
    for (size_t off = 0; off < bytes; off += stride) {
        p[off] = (char)(p[off] + 1);
    }
    uint64_t t1 = nsec_now();
    return t1 - t0;
}

static void unmap_region(void *p, size_t bytes) {
    if (munmap(p, bytes) != 0) {
        perror("munmap");
    }
}

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s --mode dram|dax --size-mb N [--path /dev/dax0.0] [--cpu 0] [--stride 4096]\n",
        prog);
}

int main(int argc, char **argv) {
    const char *mode = NULL;
    const char *path = NULL;
    size_t size_mb = 0;
    int cpu = 0;
    size_t stride = 4096;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
        else if (!strcmp(argv[i], "--path") && i + 1 < argc) path = argv[++i];
        else if (!strcmp(argv[i], "--size-mb") && i + 1 < argc) size_mb = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--stride") && i + 1 < argc) stride = strtoull(argv[++i], NULL, 10);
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
    size_t touches = (bytes + stride - 1) / stride;

    uint64_t open_ns = 0, mmap_ns = 0;
    void *region = map_region(mode, path, bytes, &open_ns, &mmap_ns);
    uint64_t touch_ns = touch_region(region, bytes, stride);

    printf("{");
    printf("\"bench\":\"touch\",");
    printf("\"mode\":\"%s\",", mode);
    if (path) printf("\"path\":\"%s\",", path);
    printf("\"cpu\":%d,", cpu);
    printf("\"size_mb\":%zu,", size_mb);
    printf("\"stride_bytes\":%zu,", stride);
    printf("\"touches\":%zu,", touches);
    printf("\"open_ns\":%" PRIu64 ",", open_ns);
    printf("\"mmap_ns\":%" PRIu64 ",", mmap_ns);
    printf("\"touch_ns\":%" PRIu64 ",", touch_ns);
    printf("\"touch_ms\":%.3f,", (double)touch_ns / 1e6);
    printf("\"us_per_touch\":%.3f", (double)touch_ns / 1000.0 / (double)touches);
    printf("}\n");

    unmap_region(region, bytes);
    return 0;
}
