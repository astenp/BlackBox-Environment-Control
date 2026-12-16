#include "darkbox/protocol.h"
#include <assert.h>

int main(void)
{
    darkbox_measurement measurement;
    const char *valid = "{\"type\":\"measurement\",\"protocol_version\":1,\"sequence\":1,\"humidity_percent\":42.5,\"temperature_celsius\":21.75,\"light_lux\":10.0,\"uptime_ms\":1000}";
    assert(darkbox_protocol_parse_line(valid, &measurement) == DARKBOX_PROTOCOL_OK);
    assert(measurement.sequence == 1 && measurement.humidity_percent == 42.5);
    assert(measurement.temperature_celsius == 21.75 && measurement.light_lux == 10.0);
    assert(darkbox_protocol_parse_line("{\"type\":\"measurement\",}", &measurement) == DARKBOX_PROTOCOL_INVALID_MESSAGE);
    assert(darkbox_protocol_parse_line("not json", &measurement) == DARKBOX_PROTOCOL_INVALID_MESSAGE);
    assert(darkbox_protocol_parse_line("{\"type\":\"measurement\",\"protocol_version\":1,\"sequence\":1,\"humidity_percent\":NaN,\"temperature_celsius\":21.75,\"light_lux\":10.0,\"uptime_ms\":1000}", &measurement) == DARKBOX_PROTOCOL_INVALID_MESSAGE);
    assert(darkbox_protocol_parse_line(NULL, &measurement) == DARKBOX_PROTOCOL_INVALID_ARGUMENT);
    return 0;
}
