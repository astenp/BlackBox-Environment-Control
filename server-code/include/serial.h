#ifndef DARKBOX_SERIAL_H
#define DARKBOX_SERIAL_H

#include <stddef.h>
#include <stdint.h>

#define DARKBOX_SERIAL_DEFAULT_DEVICE "/dev/ttyACM0"
#define DARKBOX_SERIAL_MAX_LINE 1024
#define DARKBOX_SERIAL_MIN_INTERVAL_MS 100U
#define DARKBOX_SERIAL_MAX_INTERVAL_MS 60000U

typedef struct {
    uint32_t sequence;
    double humidity_percent;
    double temperature_celsius;
    double light_lux;
    uint64_t uptime_ms;
} darkbox_measurement;

typedef struct {
    int fd;
    int mock;
    unsigned int mock_sequence;
    char rx[DARKBOX_SERIAL_MAX_LINE];
    size_t rx_length;
} darkbox_serial;

int darkbox_serial_open(darkbox_serial *serial, const char *device, unsigned int baud);
/* Returns 1 for a line, 0 for EOF, -1 for I/O error, -2 for an oversized line. */
int darkbox_serial_read_line(darkbox_serial *serial, char *line, size_t capacity);
int darkbox_serial_parse_measurement(const char *line, darkbox_measurement *measurement);
/* Writes one complete JSON object as a newline-terminated frame. */
int darkbox_serial_send_command(darkbox_serial *serial, uint32_t id, const char *command);
int darkbox_serial_set_interval(darkbox_serial *serial, uint32_t id, uint32_t interval_ms);
void darkbox_serial_close(darkbox_serial *serial);

#endif
