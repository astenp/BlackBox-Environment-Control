#define _DEFAULT_SOURCE
#include "serial.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static speed_t baud_value(unsigned int baud)
{
    switch (baud) {
    case 9600: return B9600; case 19200: return B19200; case 38400: return B38400;
    case 57600: return B57600; case 115200: return B115200; default: return 0;
    }
}

int darkbox_serial_open(darkbox_serial *serial, const char *device, unsigned int baud)
{
    struct termios options;
    speed_t speed = baud_value(baud);
    if (!serial || (!device && baud == 0) || (device && speed == 0)) { errno = EINVAL; return -1; }
    memset(serial, 0, sizeof(*serial)); serial->fd = -1;
    if (!device) { serial->mock = 1; return 0; }
    serial->fd = open(device, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (serial->fd < 0) return -1;
    if (tcgetattr(serial->fd, &options) != 0) goto fail;
    cfmakeraw(&options); (void)cfsetispeed(&options, speed); (void)cfsetospeed(&options, speed);
    options.c_cflag |= CLOCAL | CREAD; options.c_cc[VMIN] = 0; options.c_cc[VTIME] = 0;
    if (tcsetattr(serial->fd, TCSANOW, &options) != 0) goto fail;
    return 0;
fail:
    { int saved = errno; close(serial->fd); serial->fd = -1; errno = saved; return -1; }
}

int darkbox_serial_read_line(darkbox_serial *serial, char *line, size_t capacity)
{
    if (!serial || !line || capacity < 2) { errno = EINVAL; return -1; }
    if (serial->mock) {
        int n = snprintf(line, capacity, "{\"type\":\"measurement\",\"protocol_version\":1,\"sequence\":%u,\"humidity_percent\":45,\"temperature_celsius\":23,\"light_lux\":10,\"uptime_ms\":%u}", serial->mock_sequence, serial->mock_sequence * 1000U);
        ++serial->mock_sequence; return n > 0 && (size_t)n < capacity ? 1 : -1;
    }
    for (;;) {
        for (size_t i = 0; i < serial->rx_length; ++i) if (serial->rx[i] == '\n') {
            size_t n = i; if (n && serial->rx[n - 1] == '\r') --n;
            if (n + 1 > capacity) { memmove(serial->rx, serial->rx + i + 1, serial->rx_length - i - 1); serial->rx_length -= i + 1; return -2; }
            memcpy(line, serial->rx, n); line[n] = '\0';
            memmove(serial->rx, serial->rx + i + 1, serial->rx_length - i - 1); serial->rx_length -= i + 1;
            return n ? 1 : -2;
        }
        if (serial->rx_length == sizeof(serial->rx)) { serial->rx_length = 0; return -2; }
        char ch; ssize_t n = read(serial->fd, &ch, 1);
        if (n == 0) return -4;
        if (n < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK) return -4; if (errno == EINTR) continue; return -1; }
        serial->rx[serial->rx_length++] = ch;
    }
}

static const char *ws(const char *p) { while (*p && isspace((unsigned char)*p)) ++p; return p; }
static int number_field(const char *line, const char *key, double *out)
{
    char pattern[64]; if (snprintf(pattern, sizeof(pattern), "\"%s\":", key) >= (int)sizeof(pattern)) return 0;
    const char *p = strstr(line, pattern); if (!p) return 0; p = ws(p + strlen(pattern));
    char *end; errno = 0; double v = strtod(p, &end); if (end == p || errno || !isfinite(v)) return 0; *out = v; return 1;
}
int darkbox_serial_parse_measurement(const char *line, darkbox_measurement *m)
{
    double version, sequence, uptime;
    if (!line || !m || strstr(line, "\"type\":\"measurement\"") == NULL ||
        !number_field(line,"protocol_version",&version) || version != 1 ||
        !number_field(line,"sequence",&sequence) || sequence < 0 || sequence > UINT32_MAX || (double)(uint32_t)sequence != sequence ||
        !number_field(line,"uptime_ms",&uptime) || uptime < 0 || uptime >= 18446744073709551615.0 || (double)(uint64_t)uptime != uptime ||
        !number_field(line,"humidity_percent",&m->humidity_percent) ||
        !number_field(line,"temperature_celsius",&m->temperature_celsius) ||
        !number_field(line,"light_lux",&m->light_lux)) return -1;
    m->sequence = (uint32_t)sequence; m->uptime_ms = (uint64_t)uptime; return 0;
}

int darkbox_serial_send_command(darkbox_serial *serial, uint32_t id, const char *command)
{
    char frame[DARKBOX_SERIAL_MAX_LINE];
    if (!serial || !command || !*command || strpbrk(command, "\"\\\r\n") || serial->mock) { errno = EINVAL; return -1; }
    int n = snprintf(frame, sizeof(frame), "{\"type\":\"command\",\"protocol_version\":1,\"id\":%u,\"command\":\"%s\"}\n", id, command);
    if (n < 0 || (size_t)n >= sizeof(frame)) { errno = EMSGSIZE; return -1; }
    size_t done = 0; while (done < (size_t)n) { ssize_t wrote = write(serial->fd, frame + done, (size_t)n - done); if (wrote < 0) { if (errno == EINTR) continue; return -1; } done += (size_t)wrote; }
    return 0;
}
int darkbox_serial_set_interval(darkbox_serial *serial, uint32_t id, uint32_t interval_ms)
{
    char frame[DARKBOX_SERIAL_MAX_LINE];
    if (!serial || serial->mock || interval_ms < DARKBOX_SERIAL_MIN_INTERVAL_MS || interval_ms > DARKBOX_SERIAL_MAX_INTERVAL_MS) { errno = EINVAL; return -1; }
    int n = snprintf(frame, sizeof(frame), "{\"type\":\"command\",\"protocol_version\":1,\"id\":%u,\"command\":\"set_interval\",\"interval_ms\":%u}\n", id, interval_ms);
    if (n < 0 || (size_t)n >= sizeof(frame)) { errno = EMSGSIZE; return -1; }
    size_t done = 0; while (done < (size_t)n) { ssize_t wrote = write(serial->fd, frame + done, (size_t)n - done); if (wrote < 0) { if (errno == EINTR) continue; return -1; } done += (size_t)wrote; }
    return 0;
}
void darkbox_serial_close(darkbox_serial *serial) { if (serial && serial->fd >= 0) { close(serial->fd); serial->fd = -1; } }
