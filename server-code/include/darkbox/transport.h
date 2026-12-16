#ifndef DARKBOX_TRANSPORT_H
#define DARKBOX_TRANSPORT_H

#include <stddef.h>

#define DARKBOX_TRANSPORT_DEFAULT_DEVICE "/dev/ttyACM0"
#define DARKBOX_TRANSPORT_MAX_MESSAGE 1024
#define DARKBOX_TRANSPORT_RX_BUFFER 4096

typedef struct {
    int file_descriptor;
    int mock_mode;
    unsigned int mock_sequence;
    char receive_buffer[DARKBOX_TRANSPORT_RX_BUFFER];
    size_t receive_length;
    int overflowed;
} darkbox_transport;

int darkbox_transport_open(darkbox_transport *transport, const char *device_path, unsigned int baud_rate);

/* Reads one newline-terminated frame. Returns 1, 0 on EOF, or -1 on error. */
int darkbox_transport_read_line(darkbox_transport *transport, char *buffer, size_t buffer_size);
int darkbox_transport_feed(darkbox_transport *transport, const char *data, size_t data_length,
                           char *buffer, size_t buffer_size);

void darkbox_transport_close(darkbox_transport *transport);

#endif
