#define _DEFAULT_SOURCE
#include "darkbox/transport.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static speed_t baud_constant(unsigned int baud_rate)
{
    switch (baud_rate) { case 9600: return B9600; case 19200: return B19200; case 38400: return B38400; case 57600: return B57600; case 115200: return B115200; default: return 0; }
}

static int configure_serial_port(int fd, unsigned int baud_rate)
{
    struct termios settings; speed_t speed = baud_constant(baud_rate);
    if (speed == 0 || tcgetattr(fd, &settings) != 0) { errno = EINVAL; return -1; }
    cfmakeraw(&settings); cfsetispeed(&settings, speed); cfsetospeed(&settings, speed);
    settings.c_cflag |= CLOCAL | CREAD; settings.c_cc[VMIN] = 1; settings.c_cc[VTIME] = 0;
    return tcsetattr(fd, TCSANOW, &settings);
}

int darkbox_transport_open(darkbox_transport *transport, const char *device_path, unsigned int baud_rate)
{
    if (transport == NULL) { errno = EINVAL; return -1; }
    memset(transport, 0, sizeof(*transport)); transport->file_descriptor = -1;
    if (device_path == NULL) { transport->mock_mode = 1; return 0; }
    transport->file_descriptor = open(device_path, O_RDWR | O_NOCTTY);
    if (transport->file_descriptor < 0 || configure_serial_port(transport->file_descriptor, baud_rate) != 0) {
        if (transport->file_descriptor >= 0) close(transport->file_descriptor);
        transport->file_descriptor = -1; return -1;
    }
    return 0;
}

int darkbox_transport_feed(darkbox_transport *transport, const char *data, size_t data_length, char *buffer, size_t buffer_size)
{
    size_t newline = 0;
    if (transport == NULL || data == NULL || buffer == NULL || buffer_size < 2) { errno = EINVAL; return -1; }
    for (size_t i = 0; i < data_length; ++i) {
        if (data[i] == '\r') continue;
        if (transport->receive_length >= sizeof(transport->receive_buffer)) { transport->receive_length = 0; transport->overflowed = 1; return -2; }
        transport->receive_buffer[transport->receive_length++] = data[i];
        if (data[i] == '\n') {
            newline = transport->receive_length - 1;
            if (newline > DARKBOX_TRANSPORT_MAX_MESSAGE || newline >= buffer_size) { transport->receive_length = 0; transport->overflowed = 1; return -2; }
            memcpy(buffer, transport->receive_buffer, newline); buffer[newline] = '\0';
            memmove(transport->receive_buffer, transport->receive_buffer + newline + 1, transport->receive_length - newline - 1);
            transport->receive_length -= newline + 1;
            for (size_t j = i + 1; j < data_length; ++j) {
                if (data[j] == '\r') continue;
                if (transport->receive_length >= sizeof(transport->receive_buffer)) { transport->receive_length = 0; transport->overflowed = 1; return -2; }
                transport->receive_buffer[transport->receive_length++] = data[j];
            }
            return buffer[0] == '\0' ? -3 : 1;
        }
        if (transport->receive_length > DARKBOX_TRANSPORT_MAX_MESSAGE) { transport->receive_length = 0; transport->overflowed = 1; return -2; }
    }
    return 0;
}

int darkbox_transport_read_line(darkbox_transport *transport, char *buffer, size_t buffer_size)
{
    char chunk[256]; ssize_t count;
    if (transport == NULL || buffer == NULL || buffer_size < 2) { errno = EINVAL; return -1; }
    if (transport->mock_mode) {
        int written = snprintf(buffer, buffer_size, "{\"type\":\"measurement\",\"protocol_version\":1,\"sequence\":%u,\"humidity_percent\":45.0,\"temperature_celsius\":23.0,\"light_lux\":10.0,\"uptime_ms\":%u}\n", transport->mock_sequence, transport->mock_sequence * 1000U);
        ++transport->mock_sequence; return written > 0 && (size_t)written < buffer_size ? 1 : -1;
    }
    for (;;) {
        for (size_t i = 0; i < transport->receive_length; ++i) {
            if (transport->receive_buffer[i] == '\n') {
                size_t remaining = transport->receive_length - i - 1;
                if (i >= buffer_size) { transport->receive_length = 0; transport->overflowed = 1; return -2; }
                memcpy(buffer, transport->receive_buffer, i); buffer[i] = '\0';
                memmove(transport->receive_buffer, transport->receive_buffer + i + 1, remaining);
                transport->receive_length = remaining;
                return buffer[0] == '\0' ? -3 : 1;
            }
        }
        count = read(transport->file_descriptor, chunk, sizeof(chunk));
        if (count == 0) return transport->receive_length == 0 ? 0 : -1;
        if (count < 0) { return -1; }
        { int result = darkbox_transport_feed(transport, chunk, (size_t)count, buffer, buffer_size); if (result != 0) return result; }
    }
}

void darkbox_transport_close(darkbox_transport *transport)
{ if (transport != NULL && transport->file_descriptor >= 0) { close(transport->file_descriptor); transport->file_descriptor = -1; } }
