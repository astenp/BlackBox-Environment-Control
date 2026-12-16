#include "darkbox/protocol.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *skip_space(const char *cursor)
{
    while (*cursor != '\0' && isspace((unsigned char)*cursor)) ++cursor;
    return cursor;
}

static int parse_string(const char **cursor, char *out, size_t out_size)
{
    const char *source = *cursor;
    size_t length = 0;
    if (*source != '"') return 0;
    ++source;
    while (*source != '\0' && *source != '"') {
        if (*source == '\\' || (unsigned char)*source < 0x20 || length + 1 >= out_size) return 0;
        out[length++] = *source++;
    }
    if (*source != '"') return 0;
    out[length] = '\0'; *cursor = source + 1; return 1;
}

static int parse_number(const char **cursor, double *value)
{
    char *end;
    errno = 0; *value = strtod(*cursor, &end);
    if (end == *cursor || errno == ERANGE || !isfinite(*value)) return 0;
    *cursor = end; return 1;
}

darkbox_protocol_result darkbox_protocol_parse_line(const char *line, darkbox_measurement *measurement)
{
    const char *cursor; char key[32], type[20]; double number;
    int have_sequence = 0, have_humidity = 0, have_temperature = 0;
    int have_light = 0, have_uptime = 0, have_type = 0, have_version = 0;
    if (line == NULL || measurement == NULL) return DARKBOX_PROTOCOL_INVALID_ARGUMENT;
    cursor = skip_space(line); if (*cursor++ != '{') return DARKBOX_PROTOCOL_INVALID_MESSAGE;
    cursor = skip_space(cursor); if (*cursor == '}') return DARKBOX_PROTOCOL_INVALID_MESSAGE;
    for (;;) {
        if (!parse_string(&cursor, key, sizeof(key))) return DARKBOX_PROTOCOL_INVALID_MESSAGE;
        cursor = skip_space(cursor); if (*cursor++ != ':') return DARKBOX_PROTOCOL_INVALID_MESSAGE;
        cursor = skip_space(cursor);
        if (strcmp(key, "type") == 0) {
            if (!parse_string(&cursor, type, sizeof(type)) || strcmp(type, "measurement") != 0) return DARKBOX_PROTOCOL_INVALID_MESSAGE;
            have_type = 1;
        } else {
            if (!parse_number(&cursor, &number)) return DARKBOX_PROTOCOL_INVALID_MESSAGE;
            if (strcmp(key, "protocol_version") == 0) have_version = number == DARKBOX_PROTOCOL_VERSION;
            else if (strcmp(key, "sequence") == 0) { measurement->sequence = (uint32_t)number; have_sequence = number >= 0 && number <= UINT32_MAX && number == (double)measurement->sequence; }
            else if (strcmp(key, "humidity_percent") == 0) { measurement->humidity_percent = number; have_humidity = 1; }
            else if (strcmp(key, "temperature_celsius") == 0) { measurement->temperature_celsius = number; have_temperature = 1; }
            else if (strcmp(key, "light_lux") == 0) { measurement->light_lux = number; have_light = 1; }
            else if (strcmp(key, "uptime_ms") == 0) { measurement->uptime_ms = (uint64_t)number; have_uptime = number >= 0; }
            else return DARKBOX_PROTOCOL_INVALID_MESSAGE;
        }
        cursor = skip_space(cursor); if (*cursor == '}') { ++cursor; break; }
        if (*cursor++ != ',') return DARKBOX_PROTOCOL_INVALID_MESSAGE;
        cursor = skip_space(cursor);
    }
    cursor = skip_space(cursor);
    if (*cursor != '\0') return DARKBOX_PROTOCOL_INVALID_MESSAGE;
    return have_type && have_version && have_sequence && have_humidity && have_temperature && have_light && have_uptime
        ? DARKBOX_PROTOCOL_OK : DARKBOX_PROTOCOL_INVALID_MESSAGE;
}

bool darkbox_protocol_is_json_object(const char *line, size_t length)
{ return line != NULL && length >= 2 && line[0] == '{' && line[length - 1] == '}'; }
