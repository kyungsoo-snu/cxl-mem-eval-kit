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

static double seq_read_bw_MBps(void *base, size_t bytes, int repeat) {
    volatile uint64_t sum = 0;
    uint64_t *buf = (uint64_t *)base;
    size_t n = bytes / sizeof(uint64_t);

    uint64_t t0 = nsec_now();
    for (int r = 0; r < repeat; r++) {
        for (size_t i = 0; i < n; i++) sum += buf[i];
    }
    uint64_t t1 = nsec_now();

    double sec = (double)(t1 - t0) / 1e9;
    return ((double)bytes * repeat) / sec / (1024.0 * 1024.0);
}

static double seq_write_bw_MBps(void *base, size_t bytes, int repeat) {
    uint64_t *buf = (uint64_t *)base;
    size_t n = bytes / sizeof(uint64_t);

    uint64_t t0 = nsec_now();
    for (int r = 0; r < repeat; r++) {
        for (size_t i = 0; i < n; i++) buf[i] = (uint64_t)(i + r);
    }
    uint64_t t1 = nsec_now();

    double sec = (double)(t1 - t0) / 1e9;
    return ((double)bytes * repeat) / sec / (1024.0 * 1024.0);
}

static double copy_loop_bw_MBps(void *dst, void *src, size_t bytes, int repeat) {
    volatile uint64_t *d = (volatile uint64_t *)dst;
    volatile uint64_t *s = (volatile uint64_t *)src;
    size_t n = bytes / sizeof(uint64_t);

    uint64_t t0 = nsec_now();
    for (int r = 0; r < repeat; r++) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    }
    uint64_t t1 = nsec_now();

    double sec = (double)(t1 - t0) / 1e9;
    return ((double)bytes * repeat) / sec / (1024.0 * 1024.0);
}

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s --mode dram|dax --size-mb N [--path /dev/dax0.0] [--cpu 0] [--repeat 4]\n",
        prog);
}

int main(int argc, char **argv) {
    const char *mode = NULL;
    const char *path = NULL;
    size_t size_mb = 0;
    int cpu = 0;
    int repeat = 4;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
        else if (!strcmp(argv[i], "--path") && i + 1 < argc) path = argv[++i];
        else if (!strcmp(argv[i], "--size-mb") && i + 1 < argc) size_mb = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--repeat") && i + 1 < argc) repeat = atoi(argv[++i]);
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
    void *copy_dst = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (copy_dst == MAP_FAILED) {
        perror("mmap copy_dst");
        exit(1);
    }
    memset(copy_dst, 0, bytes);

    double rd = seq_read_bw_MBps(region, bytes, repeat);
    double wr = seq_write_bw_MBps(region, bytes, repeat);
    double cp = copy_loop_bw_MBps(copy_dst, region, bytes, repeat);

    printf("{");
    printf("\"bench\":\"bandwidth\",");
    printf("\"mode\":\"%s\",", mode);
    if (path) printf("\"path\":\"%s\",", path);
    printf("\"cpu\":%d,", cpu);
    printf("\"size_mb\":%zu,", size_mb);
    printf("\"repeat\":%d,", repeat);
    printf("\"seq_read_bw_MBps\":%.2f,", rd);
    printf("\"seq_write_bw_MBps\":%.2f,", wr);
    printf("\"copy_loop_bw_MBps\":%.2f", cp);
    printf("}\n");

    munmap(copy_dst, bytes);
    unmap_region(region, bytes);
    return 0;
}
