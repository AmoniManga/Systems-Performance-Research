#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

#define TRIALS 10

double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

double bench_fork(void) {
    char *args[] = {"/bin/true", NULL};
    double t0 = now_ms();
    pid_t pid = fork();
    if (pid == 0) {
        execv("/bin/true", args);
        _exit(1);
    }
    int status;
    waitpid(pid, &status, 0);
    return now_ms() - t0;
}

double bench_vfork(void) {
    char *args[] = {"/bin/true", NULL};
    double t0 = now_ms();
    pid_t pid = vfork();
    if (pid == 0) {
        execv("/bin/true", args);
        _exit(1);
    }
    int status;
    waitpid(pid, &status, 0);
    return now_ms() - t0;
}

double bench_spawn(void) {
    char *args[] = {"/bin/true", NULL};
    pid_t pid;
    double t0 = now_ms();
    if (posix_spawn(&pid, "/bin/true", NULL, NULL, args, environ) == 0) {
        int status;
        waitpid(pid, &status, 0);
    }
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
    const char *labels[4] = {"0MB", "16MB", "64MB", "128MB"};
    size_t sizes[4] = {
        0,
        16UL * 1024 * 1024,
        64UL * 1024 * 1024,
        128UL * 1024 * 1024
    };

    for (int m = 0; m < 4; m++) {
        char *mem = NULL;
        if (sizes[m] > 0) {
            mem = malloc(sizes[m]);
            if (mem == NULL) {
                perror("malloc");
                return 1;
            }
            memset(mem, 1, sizes[m]);
        }

        double t_fork[TRIALS], t_vfork[TRIALS], t_spawn[TRIALS];
        for (int i = 0; i < TRIALS; i++) {
            t_fork[i] = bench_fork();
            t_vfork[i] = bench_vfork();
            t_spawn[i] = bench_spawn();
        }

        printf("=== Heap Footprint: %s ===\n", labels[m]);
        print_stats("fork+exec", labels[m], t_fork);
        print_stats("vfork+exec", labels[m], t_vfork);
        print_stats("posix_spawn", labels[m], t_spawn);
        printf("\n");

        if (mem != NULL) {
            free(mem);
        }
    }

    return 0;
}