/* KEY1, KEY2 and the PIR, as gpio-keys devices. */
#include "input.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "pins.h"

#define MAX_EVENT_DEVICES 16
#define MAX_OURS          3
#define KEY_BYTES         (KEY_MAX / 8 + 1)

static struct pollfd devices[MAX_OURS];
static int device_count;
static bool pir_high_at_start;

static bool has_bit(const unsigned char *bits, int code)
{
    return (bits[code / 8] & (1u << (code % 8))) != 0;
}

/* Event numbers change between boots, so devices are known by their key codes. */
static bool is_ours(int fd)
{
    unsigned char can_send[KEY_BYTES] = {0};
    unsigned char is_down[KEY_BYTES] = {0};

    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof can_send), can_send) < 0)
        return false;
    /* evdev reports only changes, so a PIR that is already high is read here. */
    if (has_bit(can_send, KEYCODE_PIR) && ioctl(fd, EVIOCGKEY(sizeof is_down), is_down) >= 0)
        pir_high_at_start = has_bit(is_down, KEYCODE_PIR);
    return has_bit(can_send, KEYCODE_KEY1) || has_bit(can_send, KEYCODE_KEY2) ||
           has_bit(can_send, KEYCODE_PIR);
}

int input_open(void)
{
    device_count = 0;
    pir_high_at_start = false;
    for (int i = 0; i < MAX_EVENT_DEVICES && device_count < MAX_OURS; i++) {
        char path[32];
        int fd;

        snprintf(path, sizeof path, "/dev/input/event%d", i);
        fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0)
            continue;
        if (is_ours(fd))
            devices[device_count++] = (struct pollfd){.fd = fd, .events = POLLIN};
        else
            close(fd);
    }
    if (device_count < MAX_OURS) {
        fprintf(stderr, "input: found %d of %d gpio-keys devices\n", device_count, MAX_OURS);
        input_close();
        return -ENODEV;
    }
    return 0;
}

/* value: 0 released, 1 pressed, 2 repeat. Key releases, repeats and SYN give no event. */
static bool to_event(const struct input_event *ev, event_t *out)
{
    if (ev->type != EV_KEY)
        return false;
    if (ev->code == KEYCODE_PIR && ev->value != 2) {
        *out = (ev->value == 1) ? EVENT_PIR_ON : EVENT_PIR_OFF;
        return true;
    }
    if (ev->value != 1)
        return false;
    if (ev->code == KEYCODE_KEY1)
        *out = EVENT_KEY1;
    else if (ev->code == KEYCODE_KEY2)
        *out = EVENT_KEY2;
    else
        return false;
    return true;
}

int input_wait_event(event_t *out, int timeout_ms)
{
    struct input_event ev;

    if (pir_high_at_start) {
        pir_high_at_start = false;
        *out = EVENT_PIR_ON;
        return 1;
    }
    if (poll(devices, (nfds_t)device_count, timeout_ms) <= 0)
        return 0;
    for (int i = 0; i < device_count; i++) {
        if ((devices[i].revents & (POLLERR | POLLHUP)) != 0)
            return -EIO;
        if ((devices[i].revents & POLLIN) == 0)
            continue;
        if (read(devices[i].fd, &ev, sizeof ev) != (ssize_t)sizeof ev)
            return 0;
        return to_event(&ev, out) ? 1 : 0;
    }
    return 0;
}

void input_close(void)
{
    for (int i = 0; i < device_count; i++)
        close(devices[i].fd);
    device_count = 0;
}
