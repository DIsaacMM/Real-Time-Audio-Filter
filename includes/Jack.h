/**
 * @file    Jack.h
 * @brief   High-level driver for the audio jack output (CS43L22 codec).
 * @details This module wraps the low-level CS43L22 driver and exposes a
 *          simple API so the application only needs to call jack_init()
 *          to get the audio jack ready for use.
 */

#ifndef JACK_H
#define JACK_H

#include <stdint.h>
#include "stm32f4xx.h"
#include "GPIO.h"
#include "I2C.h"
#include "CS43L22.h"
#include "I2S.h"
#include "DMA.h"


/**
 * @brief   Initialize the audio jack.
 * @details Initializes the I2C bus, performs the CS43L22 hardware reset
 *          and register configuration, and leaves the jack ready to use
 *          with default output (headphones) and default volume.
 */
void jack_init(void);

/**
 * @brief   Configure the I2C GPIO pins (PB6 = SCL, PB9 = SDA).
 * @details Sets both pins to Alternate Function 4, open-drain, and
 *          very high speed, as required by the I2C peripheral.
 */
void jack_i2c_gpio_init(void); 

/**
 * @brief   Enable the audio jack output.
 * @details Powers up the codec and enables the headphone output.
 */
void jack_enable(void);

/**
 * @brief   Disable the audio jack output.
 * @details Turns off the headphone output and puts the codec in low power.
 */
void jack_disable(void);

/**
 * @brief   Set the master volume.
 * @param   vol  Volume level (0 = mute, 255 = maximum).
 */
void jack_setVolume(uint8_t vol);

/**
 * @brief   Mute the audio output.
 */
void jack_mute(void);

/**
 * @brief   Unmute the audio output.
 */
void jack_unmute(void);

/**
 * @brief   Select the headphone output.
 * @details Headphones ON, speakers OFF.
 */
void jack_selectHeadphones(void);

/**
 * @brief   Select the speaker output.
 * @details Headphones OFF, speakers ON.
 */
void jack_selectSpeakers(void);

#endif /* JACK_H */