/**
 * @file I2S.h
 * @brief I2S peripheral driver header file for STM32F4xx microcontrollers
 *
 * This file contains function prototypes and type definitions for
 * audio transmission using the I2S peripheral (SPI3 in I2S mode).
 *
 * @authors David Mijares
 */

#ifndef I2S_H
#define I2S_H

#include <stdint.h>
#include "stm32f4xx.h"
#include "GPIO.h" 
#include "DMA.h"  

/**
 * @brief Configures the PLLI2S to generate the audio clock (MCLK).
 *
 * The CS43L22 codec requires a master clock of 12.288 MHz. This function
 * configures the PLLI2S to provide that clock. It must be called before
 * configuring the I2S peripheral.
 *
 * @return No return value
 */
void i2s_pll_init(void);

/**
 * @brief Initializes the I2S3 peripheral in Master Transmit mode.
 *
 * Configures the GPIO pins (PA4, PC7, PC10, PC12) as Alternate Function 6,
 * enables the SPI3 clock, and sets up the I2S registers (I2SCFGR and I2SPR)
 * for 16-bit audio transmission. The MCLK output is enabled.
 *
 * @return No return value
 */
void i2s_init(void);

/**
 * @brief Configures the DMA stream to transmit audio to the I2S.
 *
 * Sets up the DMA to move data from the specified memory buffer to the
 * I2S data register (SPI3->DR) in circular mode, so audio plays continuously.
 *
 * @param buffer Pointer to the audio sample buffer (16-bit samples).
 * @param size   Number of samples in the buffer.
 * @return No return value
 */
void i2s_configDMA(uint16_t *buffer, uint16_t size);

/**
 * @brief Starts the DMA transmission to the I2S.
 *
 * Enables the DMA request in the SPI3 control register, starts the DMA stream,
 * and enables the I2S peripheral so it begins sending data to the codec.
 *
 * @return No return value
 */
void i2s_startDMA(void);

/**
 * @brief Stops the I2S transmission and DMA.
 *
 * Disables the DMA stream and the I2S peripheral. Useful for stopping
 * playback or reconfiguring the audio path.
 *
 * @return No return value
 */
void i2s_stop(void);

#endif /* I2S_H */