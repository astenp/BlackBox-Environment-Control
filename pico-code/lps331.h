#include <stdint.h>

int lps331_write(uint8_t r, uint8_t x);
int lps331_read(uint8_t r, uint8_t *b, uint16_t l);

float lps331_readPressure();
void lps331_wakeup();