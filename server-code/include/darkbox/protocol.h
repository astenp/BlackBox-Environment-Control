#ifndef DARKBOX_PROTOCOL_H
#define DARKBOX_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DARKBOX_PROTOCOL_VERSION 1

typedef struct {
    uint32_t sequence;
    double humidity_percent;
    double temperature_celsius;
    double light_lux;
    uint64_t uptime_ms;
} darkbox_measurement;

typedef enum {
    DARKBOX_PROTOCOL_OK = 0,
    DARKBOX_PROTOCOL_INVALID_ARGUMENT,
    DARKBOX_PROTOCOL_INVALID_MESSAGE
} darkbox_protocol_result;

darkbox_protocol_result darkbox_protocol_parse_line(
    const char *line,
    darkbox_measurement *measurement);

bool darkbox_protocol_is_json_object(const char *line, size_t length);

#endif
