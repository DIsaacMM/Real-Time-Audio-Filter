// CS43L22.h
#ifndef CS43L22_H
#define CS43L22_H

#include <stdint.h>
#include "I2C.h"
#include "GPIO.h"
#include "Timer.h"

#define CS43L22_ADDR  0x4A // Dirección I2C de 7 bits

void cs43l22_init(i2c_t i2c_idx);
void cs43l22_setVolume(i2c_t i2c_idx, uint8_t volume);
void cs43l22_writeReg(i2c_t i2c_idx, uint8_t reg, uint8_t data); 

#endif