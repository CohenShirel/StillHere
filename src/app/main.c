/* Starts the threads, sends the heartbeat, stops on a signal. */
#include <errno.h>
#include <getopt.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "log.h"
#include "state.h"
#include "threads.h"

/* /tmp and /var are in RAM and are lost at power-off. */
#define DEFAULT_CALIB_PATH "/root/stillhere/calib.bin"

typedef struct {
    const char *replay_path;
    const char *calib_path;
    const char *log_path;
    int run_for_s;    /* 0: no limit */
    int heartbeat_fd; /* -1: no supervisor */
} options_t;

static int parse_number(const char *text, int *out)
{
    char *end;
    long value = strtol(text, &end, 10);

    if (end == text || *end != '\0' || value < 0 || value > 1000000)
        return -EINVAL;
    *out = (int)value;
    return 0;
}

static int parse_options(int argc, char **argv, options_t *opt)
{
    static const struct option long_options[] = {
        {"replay", required_argument, NULL, 'r'},       {"calib", required_argument, NULL, 'c'},
        {"log", required_argument, NULL, 'l'},          {"run-for", required_argument, NULL, 't'},
        {"heartbeat-fd", required_argument, NULL, 'b'}, {0},
    };
    int rc = 0;
    int c;

    *opt = (options_t){.calib_path = DEFAULT_CALIB_PATH, .heartbeat_fd = -1};
    while (rc == 0 && (c = getopt_long(argc, argv, "", long_options, NULL)) != -1) {
        if (c == 'r')
            opt->replay_path = optarg;
        else if (c == 'c')
            opt->calib_path = optarg;
        else if (c == 'l')
            opt->log_path = optarg;
        else if (c == 't')
            rc = parse_number(optarg, &opt->run_for_s);
        else if (c == 'b')
            rc = parse_number(optarg, &opt->heartbeat_fd);
        else
            rc = -EINVAL;
    }
    if (rc < 0 || optind < argc) {
        fprintf(stderr, "usage: stillhere [--replay <file>] [--calib <file>] [--log <file>]"
                        " [--run-for <seconds>] [--heartbeat-fd <fd>]\n");
        return -EINVAL;
    }
    return 0;
}

/* Counts from the kernel's start, so a restarted app does not warm up again. */
static uint64_t warmup_left_ms(void)
{
    struct timespec up;
    uint64_t up_ms;

    clock_gettime(CLOCK_BOOTTIME, &up);
    up_ms = (uint64_t)up.tv_sec * 1000u + (uint64_t)up.tv_nsec / 1000000u;
    return up_ms >= STATE_WARMUP_MS ? 0 : STATE_WARMUP_MS - up_ms;
}

static bool all_threads_alive(void)
{
    static const char *const names[THREAD_COUNT] = {
        [THREAD_CAMERA] = "camera",
        [THREAD_INPUT] = "input",
        [THREAD_DECISION] = "decision",
        [THREAD_DISPLAY] = "display",
    };
    static unsigned before[THREAD_COUNT];
    unsigned now[THREAD_COUNT];
    bool alive = true;

    threads_progress(now);
    for (int i = 0; i < THREAD_COUNT; i++) {
        if (now[i] == before[i]) {
            fprintf(stderr, "main: the %s thread is stuck\n", names[i]);
            alive = false;
        }
        before[i] = now[i];
    }
    return alive;
}

/* One heartbeat byte a second, only if all four threads moved. */
static int run(const options_t *opt, const sigset_t *stop_signals)
{
    const struct timespec one_second = {.tv_sec = 1};

    for (int second = 1; opt->run_for_s == 0 || second <= opt->run_for_s; second++) {
        if (sigtimedwait(stop_signals, NULL, &one_second) > 0)
            return 0;
        if (!all_threads_alive() || opt->heartbeat_fd < 0)
            continue;
        if (write(opt->heartbeat_fd, "h", 1) < 0 && errno == EPIPE) {
            fprintf(stderr, "main: the supervisor is gone\n");
            return -EPIPE;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    options_t opt;
    sigset_t stop_signals;
    int rc;

    if (parse_options(argc, argv, &opt) < 0)
        return EXIT_FAILURE;
    /* Blocked in every thread. run() takes them with sigtimedwait(). */
    sigemptyset(&stop_signals);
    sigaddset(&stop_signals, SIGINT);
    sigaddset(&stop_signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &stop_signals, NULL);
    /* If the supervisor died, write() returns EPIPE instead of killing us. */
    signal(SIGPIPE, SIG_IGN);

    if (opt.log_path != NULL && log_open(opt.log_path) < 0) {
        fprintf(stderr, "main: cannot open the log file %s\n", opt.log_path);
        return EXIT_FAILURE;
    }
    if (threads_start(opt.replay_path, opt.calib_path, warmup_left_ms()) < 0)
        return EXIT_FAILURE;
    rc = run(&opt, &stop_signals);
    threads_stop();
    log_close();
    return rc == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
