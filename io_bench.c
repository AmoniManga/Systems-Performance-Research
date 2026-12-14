#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <math.h>
#include <sys/mman.h>
#include <sys/sendfile.h>
#include <sys/stat.h>

#define TRIALS 10
#define BUF_SIZE 4096

double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

void create_test_file(const char *path, size_t size) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        exit(1);
    }
    char buf[BUF_SIZE];
    memset(buf, 'A', sizeof(buf));
    size_t left = size;
    while (left > 0) {
        size_t chunk = left < sizeof(buf) ? left : sizeof(buf);
        ssize_t w = write(fd, buf, chunk);
        if (w <= 0) {
            perror("write");
            exit(1);
        }
        left -= (size_t)w;
    }
    fsync(fd);
    close(fd);
}

double bench_unbuffered(const char *src, const char *dst) {
    double t0 = now_ms();
    int in_fd = open(src, O_RDONLY);
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    char buf[BUF_SIZE];
    ssize_t n;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t w = write(out_fd, buf, (size_t)n);
        (void)w;
    }
    fsync(out_fd);
    close(in_fd);
    close(out_fd);
    return now_ms() - t0;
}

double bench_buffered(const char *src, const char *dst) {
    double t0 = now_ms();
    FILE *in = fopen(src, "rb");
    FILE *out = fopen(dst, "wb");
    char buf[BUF_SIZE];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        fwrite(buf, 1, n, out);
    }
    fflush(out);
    fsync(fileno(out));
    fclose(in);
    fclose(out);
    return now_ms() - t0;
}

double bench_mmap(const char *src, const char *dst, size_t size) {
    double t0 = now_ms();
    int in_fd = open(src, O_RDONLY);
    int out_fd = open(dst, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (ftruncate(out_fd, (off_t)size) < 0) {
        perror("ftruncate");
        exit(1);
    }
    void *in_map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, in_fd, 0);
    void *out_map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, out_fd, 0);
    memcpy(out_map, in_map, size);
    msync(out_map, size, MS_SYNC);
    munmap(in_map, size);
    munmap(out_map, size);
    close(in_fd);
    close(out_fd);
    return now_ms() - t0;
}

double bench_sendfile(const char *src, const char *dst, size_t size) {
    double t0 = now_ms();
    int in_fd = open(src, O_RDONLY);
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    off_t offset = 0;
    size_t left = size;
    while (left > 0) {
        ssize_t s = sendfile(out_fd, in_fd, &offset, left);
        if (s <= 0) {
            break;
        }
        left -= (size_t)s;
    }
    fsync(out_fd);
    close(in_fd);
    close(out_fd);
    return now_ms() - t0;
}

void print_stats(const char *name, const char *label, double times[]) {
    double sum = 0.0;
    double min_v = times[0];
    double max_v = times[0];
    for (int i = 0; i < TRIALS; i++) {
        sum += times[i];
        if (times[i] < min_v) min_v = times[i];
        if (times[i] > max_v) max_v = times[i];
    }
    double mean = sum / TRIALS;
    double sq_sum = 0.0;
    for (int i = 0; i < TRIALS; i++) {
        double diff = times[i] - mean;
        sq_sum += diff * diff;
    }
    double std_dev = sqrt(sq_sum / TRIALS);

    printf("%-12s | %-10s | Mean: %8.3f ms | Std: %7.3f ms | Min: %8.3f ms | Max: %8.3f ms\n",
           name, label, mean, std_dev, min_v, max_v);
    printf("  Raw trials: ");
    for (int i = 0; i < TRIALS; i++) {
        printf("%.3f%s", times[i], i < TRIALS - 1 ? ", " : "\n");
    }
}

int main(void) {
    const char *labels[3] = {"64KB", "4MB", "32MB"};
    size_t sizes[3] = {64 * 1024, 4 * 1024 * 1024, 32 * 1024 * 1024};
    const char *src = "/tmp/io_src.bin";
    const char *dst = "/tmp/io_dst.bin";

    for (int s = 0; s < 3; s++) {
        create_test_file(src, sizes[s]);
        double t_unbuf[TRIALS], t_buf[TRIALS], t_mmap[TRIALS], t_send[TRIALS];

        for (int i = 0; i < TRIALS; i++) {
            t_unbuf[i] = bench_unbuffered(src, dst);
            t_buf[i] = bench_buffered(src, dst);
            t_mmap[i] = bench_mmap(src, dst, sizes[s]);
            t_send[i] = bench_sendfile(src, dst, sizes[s]);
        }

        printf("=== Size: %s ===\n", labels[s]);
        print_stats("read/write", labels[s], t_unbuf);
        print_stats("fread/fwrite", labels[s], t_buf);
        print_stats("mmap", labels[s], t_mmap);
        print_stats("sendfile", labels[s], t_send);
        printf("\n");
    }

    unlink(src);
    unlink(dst);
    return 0;
}