/* Simulated keys and PIR for the PC: one character per event on standard input. */
#include "input.h"

#include <errno.h>
#include <poll.h>
#include <stdbool.h>
#include <time.h>
#include <unistd.h>

/* '1' = KEY1, '2' = KEY2, 'p' = the PIR output goes high, 'o' = it goes low.
 * 'x' hangs the calling thread for ever: a stuck thread for the supervisor test. */

static bool stdin_closed;

int input_open(void)
{
    stdin_closed = false;
    return 0;
}

static bool to_event(char c, event_t *out)
{
    switch (c) {
    case '1':
        *out = EVENT_KEY1;
        return true;
    case '2':
        *out = EVENT_KEY2;
        return true;
    case 'p':
        *out = EVENT_PIR_ON;
        return true;
    case 'o':
        *out = EVENT_PIR_OFF;
        return true;
    case 'x':
        for (;;)
            pause();
    default:
        return false; /* the newline after every key, or a typo */
    }
}

static void sleep_ms(int ms)
{
    struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000L};

    nanosleep(&ts, NULL);
}

int input_wait_event(event_t *out, int timeout_ms)
{
    struct pollfd pfd = {.fd = STDIN_FILENO, .events = POLLIN};
    char c;
    ssize_t n;

    /* A closed stdin is always "readable", so poll() would return at once, forever. */
    if (stdin_closed) {
        sleep_ms(timeout_ms);
        return 0;
    }
    if (poll(&pfd, 1, timeout_ms) <= 0)
        return 0;
    n = read(STDIN_FILENO, &c, 1);
    if (n < 0)
        return errno == EINTR ? 0 : -errno;
    if (n == 0) {
        stdin_closed = true;
        return 0;
    }
    return to_event(c, out) ? 1 : 0;
}

void input_close(void)
{
}
