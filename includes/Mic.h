/**
 * @file Mic.h
 * @brief High-level microphone driver header file
 *
 * This file contains function prototypes and type definitions for
 * simplified microphone reading using the ADC peripheral.
 */

#ifndef MIC_H
#define MIC_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "ADC.h"
#include "GPIO.h"
#include "stm32f4xx.h"
#include "DMA.h"
#include "TIM.h"

/**
 * @brief Initializes a microphone on a specific ADC channel.
 *
 * Initializes the selected ADC peripheral, configures the GPIO pin as
 * analog input (MODER = 11), and sets the channel for regular conversions.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external channel number where the mic is connected (0 to 15)
 * @param p       GPIO port of the analog pin
 * @param pin     GPIO pin number
 * @return No return value
 *
 * @note If channel is invalid (>15), the function returns without configuring.
 */
void mic_init(adc_t a, uint8_t channel, port_t p, uint8_t pin);

/**
 * @brief Starts an ADC conversion on the microphone channel.
 *
 * Triggers a conversion on the selected ADC and channel. The user can
 * choose between single conversion (one reading) or continuous conversion
 * (repeated readings until stopped with adc_stopContinuousConversion).
 *
 * @param a          ADC index (adc1, adc2, adc3)
 * @param channel    ADC external channel number to convert (0 to 15)
 * @param conversion Conversion mode:
 *                   - 0: Single conversion (one reading, then stops)
 *                   - 1: Continuous conversion (repeated readings until stopped)
 * @return No return value
 *
 * @note If channel is invalid (>15), the function returns without starting.
 * @note For continuous mode, call adc_stopContinuousConversion(a) to stop.
 * @note This function is intended for manual/polling tests. For audio with
 *       DMA, the ADC is triggered by a Timer instead.
 */
void mic_startConversion(adc_t a, uint8_t channel, uint8_t conversion);

/**
 * @brief Reads the last converted value from the microphone.
 *
 * Returns the digital value from the most recent ADC conversion on the
 * selected ADC. This function waits for the End Of Conversion (EOC) flag
 * before reading the data register, so it blocks until the conversion
 * completes.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return uint32_t The digital conversion result (0-4095 for 12-bit resolution),
 *         or 0 if the ADC index is invalid.
 *
 * @note This function is intended for manual/polling tests. In the final
 *       DMA-based audio path, samples are moved to memory automatically
 *       and this function is not used.
 */
uint32_t mic_readValue(adc_t a);

void mic_initDMA(adc_t a, uint8_t channel, port_t p, uint8_t pin,
                 uint16_t *buffer, uint16_t block_size);
void mic_startDMA(adc_t a);

/**
 * @brief DMA2 Stream 0 interrupt handler for microphone capture.
 *
 * This ISR is triggered when the DMA finishes filling either half
 * of the circular buffer. It only sets the corresponding software
 * flag and clears the hardware interrupt flag. The actual audio
 * processing must be done in the main loop.
 */
void DMA2_Stream0_IRQHandler(void);

void mic_stopDMA(adc_t a);
uint16_t* mic_getBuffer(void);
uint16_t  mic_getBlockSize(void);
bool      mic_isHalfReady(void);
bool      mic_isFullReady(void);
void      mic_clearFlags(void);

#endif /* MIC_H */