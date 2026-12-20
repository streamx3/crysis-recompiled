/* launch.c: start a program several times and print how long each run took, wall clock from spawn to exit.
   Usage: launch RUNS TIMEOUT_S PROGRAM [ARGS...]
   One line per run: "launch <i>: <seconds> s rc=<exit code or signal>"; a run that passes TIMEOUT_S is
   killed and reported as "timeout". Built natively, so the time includes everything Rosetta 2 does
   before an x86-64 program's first instruction (translation on first launch). */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: launch RUNS TIMEOUT_S PROGRAM [ARGS...]\n");
        return 2;
    }
    int runs = atoi(argv[1]);
    double limit = atof(argv[2]);
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i <= runs; i++) {
        pid_t pid;
        double t0 = now();
        int rc = posix_spawn(&pid, argv[3], NULL, NULL, argv + 3, environ);
        if (rc != 0) {
            printf("launch %d: spawn failed: %d\n", i, rc);
            return 1;
        }
        int st = 0, done = 0;
        while (!done) {
            pid_t w = waitpid(pid, &st, WNOHANG);
            if (w == pid)
                done = 1;
            else if (w < 0 && errno != EINTR)
                done = 2;
            else if (now() - t0 > limit) {
                kill(pid, SIGKILL);
                waitpid(pid, &st, 0);
                done = 3;
            } else {
                struct timespec d = {0, 1000000};
                nanosleep(&d, NULL);
            }
        }
        double t = now() - t0;
        if (done == 3)
            printf("launch %d: timeout after %.3f s\n", i, t);
        else if (WIFSIGNALED(st))
            printf("launch %d: %.3f s rc=signal %d\n", i, t, WTERMSIG(st));
        else
            printf("launch %d: %.3f s rc=%d\n", i, t, WEXITSTATUS(st));
    }
    return 0;
}
