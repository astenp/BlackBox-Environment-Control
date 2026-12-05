/*
* The LPS331 is a digital pressure sensor/barometer
* 
* 
*/

#include "lps331.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include <stdint.h>

#define LPS331_ADDR   0x5D
#define I2C_PORT i2c0


int lps331_write(uint8_t r, uint8_t x){
    uint8_t buf[2] = {r, x};
    return i2c_write_blocking(I2C_PORT, LPS331_ADDR, buf, 2, false);
}

int lps331_read(uint8_t r, uint8_t *b, uint16_t l){
    r |= 0x80; // need auto-increment for multiple byte data
    i2c_write_blocking(I2C_PORT, LPS331_ADDR, &r, 1, true); 
    return i2c_read_blocking(I2C_PORT, LPS331_ADDR, b, l, false);
}

float lps331_readPressure(){
    uint8_t tab[3];

    lps331_read(0x28, tab, 3);

    uint32_t raw_pressure = ((uint32_t)tab[0])|((uint32_t)tab[1] << 8)|((uint32_t)tab[2] << 16);
    float pressure = raw_pressure/4096.0f;
    return pressure;
}

void lps331_wakeup(){
    lps331_write(0x20, 0x90);
}