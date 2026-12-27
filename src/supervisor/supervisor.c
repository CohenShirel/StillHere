/* The supervisor: starts the app, restarts it when it dies or goes silent, and feeds the
 * hardware watchdog as long as the supervisor itself is alive. */
#include <errno.h>
#include <fcntl.h>
#include <linux/watchdog.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BEAT_TIMEOUT_MS    3000 /* the app writes one byte a second while it is healthy */
#define LOOP_MS            1000 /* how often the watchdog is fed */
#define RESTART_PAUSE_MS   1000
#define STOP_PATIENCE_MS   3000 /* time the app gets to stop on SIGTERM before SIGKILL */
#define WATCHDOG_TIMEOUT_S 10   /* the board resets after this long without a feed */
#define MAX_APP_ARGS       16

static int watchdog_fd = -1;

/* Set from a signal handler, so it is the one type that C guarantees for that. */
static volatile sig_atomic_t stop_requested;

static void on_stop_signal(int sig)
{
    (void)sig;
    stop_requested = 1;
}

static uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void sleep_ms(long ms)
{
    struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};

    nanosleep(&ts, NULL);
}

/* ---- watchdog ---- */

/* O_CLOEXEC: the app must not inherit the watchdog, or closing it here would not release it. */
static int watchdog_open(const char *path)
{
    int timeout_s = WATCHDOG_TIMEOUT_S;

    watchdog_fd = open(path, O_WRONLY | O_CLOEXEC);
    if (watchdog_fd < 0)
        return -errno;
    if (ioctl(watchdog_fd, WDIOC_SETTIMEOUT, &timeout_s) < 0)
        return -errno;
    return 0;
}

static void watchdog_feed(void)
{
    if (watchdog_fd >= 0 && ioctl(watchdog_fd, WDIOC_KEEPALIVE, 0) < 0)
        fprintf(stderr, "supervisor: cannot feed the watchdog: %s\n", strerror(errno));
}

/* The letter 'V' before close tells the driver that this is an orderly stop, so it disarms
 * instead of resetting the board ("magic close"). */
static void watchdog_close(void)
{
    if (watchdog_fd < 0)
        return;
    if (write(watchdog_fd, "V", 1) != 1)
        fprintf(stderr, "supervisor: cannot disarm the watchdog: %s\n", strerror(errno));
    close(watchdog_fd);
    watchdog_fd = -1;
}

/* ---- the app ---- */

/* In the child: runs the app with "--heartbeat-fd <n>" added to its arguments. */
static void exec_app(char **app, int app_argc, int beat_fd)
{
    char *argv[MAX_APP_ARGS + 3];
    char fd_text[12];

    snprintf(fd_text, sizeof fd_text, "%d", beat_fd);
    for (int i = 0; i < app_argc; i++)
        argv[i] = app[i];
    argv[app_argc] = "--heartbeat-fd";
    argv[app_argc + 1] = fd_text;
    argv[app_argc + 2] = NULL;
    execv(argv[0], argv);
    fprintf(stderr, "supervisor: cannot run %s: %s\n", argv[0], strerror(errno));
    _exit(127);
}

/* Starts the app with a pipe to it. Returns its pid and the read end of the pipe in
 * *beat_fd, or -1. */
static pid_t start_app(char **app, int app_argc, int *beat_fd)
{
    int ends[2];
    pid_t pid;

    if (pipe(ends) < 0)
        return -1;
    pid = fork();
    if (pid == 0) {
        close(ends[0]);
        exec_app(app, app_argc, ends[1]);
    }
    close(ends[1]);
    if (pid < 0) {
        close(ends[0]);
        return -1;
    }
    *beat_fd = ends[0];
    return pid;
}

/* Waits up to LOOP_MS for heartbeat bytes. Returns 1 if some came, 0 if not, and -1 if the
 * pipe was closed, which means the app is gone. */
static int wait_for_beat(int beat_fd)
{
    struct pollfd pfd = {.fd = beat_fd, .events = POLLIN};
    char beats[16];
    ssize_t n;

    if (poll(&pfd, 1, LOOP_MS) <= 0)
        return 0; /* nothing yet, or a signal interrupted the wait */
    n = read(beat_fd, beats, sizeof beats);
    if (n > 0)
        return 1;
    return n == 0 ? -1 : 0;
}

/* Watches one run of the app. Returns when it exited, went silent, or we were told to stop. */
static void watch_app(int beat_fd)
{
    uint64_t last_beat_ms = now_ms();

    while (!stop_requested) {
        int rc;

        watchdog_feed();
        rc = wait_for_beat(beat_fd);
        if (rc < 0) {
            fprintf(stderr, "supervisor: the app exited\n");
            return;
        }
        if (rc > 0)
            last_beat_ms = now_ms();
        if (now_ms() - last_beat_ms > BEAT_TIMEOUT_MS) {
            fprintf(stderr, "supervisor: no heartbeat for %d ms\n", BEAT_TIMEOUT_MS);
            return;
        }
    }
}

/* Makes sure the app is gone and collected, so no zombie stays behind. On an orderly stop
 * it first gets SIGTERM and a few seconds; a silent app is killed at once. */
static void end_app(pid_t pid, bool politely)
{
    if (politely) {
        kill(pid, SIGTERM);
        for (int waited_ms = 0; waited_ms < STOP_PATIENCE_MS; waited_ms += 100) {
            if (waitpid(pid, NULL, WNOHANG) != 0)
                return;
            sleep_ms(100);
        }
    }
    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
}

/* Restarts the app for ever, with a short pause. The watchdog keeps being fed: resetting
 * the board would not fix a crashing app, and would add five minutes of warm-up. */
static void run(char **app, int app_argc)
{
    while (!stop_requested) {
        int beat_fd;
        pid_t pid = start_app(app, app_argc, &beat_fd);

        if (pid > 0) {
            watch_app(beat_fd);
            end_app(pid, stop_requested != 0);
            close(beat_fd);
        } else {
            fprintf(stderr, "supervisor: cannot start the app: %s\n", strerror(errno));
        }
        if (!stop_requested) {
            watchdog_feed();
            sleep_ms(RESTART_PAUSE_MS);
        }
    }
}

int main(int argc, char **argv)
{
    struct sigaction on_stop = {.sa_handler = on_stop_signal};
    int first = 1;

    if (argc > 3 && strcmp(argv[1], "--watchdog") == 0) {
        int rc = watchdog_open(argv[2]);

        if (rc < 0)
            fprintf(stderr, "supervisor: no watchdog at %s: %s\n", argv[2], strerror(-rc));
        first = 3;
    }
    if (first >= argc || argc - first > MAX_APP_ARGS) {
        fprintf(stderr, "usage: stillhere-supervisor [--watchdog <device>] <app> [args]\n");
        return 1;
    }
    /* No SA_RESTART: a signal must interrupt poll() so the loop sees the flag at once. */
    sigaction(SIGTERM, &on_stop, NULL);
    sigaction(SIGINT, &on_stop, NULL);
    /* A closed ssh session sends SIGHUP. Dying on it would leave the watchdog armed. */
    sigaction(SIGHUP, &on_stop, NULL);
    run(&argv[first], argc - first);
    watchdog_close();
    return 0;
}
