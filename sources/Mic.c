/**
 * @file Mic.c
 * @brief High-level microphone driver for ADC-based microphone
 * 
 * This file provides a simplified interface for reading analog data sent by a 
 * microphone using the ADC peripheral. It wraps the low-level ADC driver functions
 * and provides mode selection for single or continuous conversions.
 *
 */

#include "Mic.h"

/**
 * @brief Initializes a microphone on a specific ADC channel.
 *
 * Initializes the selected ADC peripheral, configures the GPIO pin as
 * analog input (MODER = 11), and sets the channel for regular conversions.
 * DMA (if needed) must be configured separately with adc_configDMA().
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external channel number where the mic is connected (0 to 15)
 * @param p       GPIO port of the analog pin
 * @param pin     GPIO pin number
 * @return No return value
 *
 * @note If channel is invalid (>15), the function returns without configuring.
 */
void mic_init(adc_t a, uint8_t channel, port_t p, uint8_t pin)
{
    if (a >= ADC_SIZE) return;    // Validate ADC index
    if (channel > 15) return;     // Validate external channel (0-15)
    
    uint8_t mode = 3;             // GPIO pin to analog mode (MODER = 11)

    // Initialize ADC peripheral to default state
    adc_init(a); 

    gpio_setPinMode(p, pin, mode);

    // Configure the specified channel for regular ADC conversions
    adc_setChannel(a, channel); 
}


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
void mic_startConversion(adc_t a, uint8_t channel, uint8_t conversion)
{
    if (a >= ADC_SIZE) return;    // Validate ADC index
    if (channel > 15) return;     // Validate external channel (0-15)
    
    // Select conversion mode based on 'conversion' parameter
    // conversion = 0: Single conversion (one-time reading)
    // conversion = 1: Continuous conversion (continuous readings)
    if(conversion == 0)
    {
        adc_startSingleConversion(a);           // Start one conversion and stop
    }
    else if(conversion == 1)
    {
        adc_startContinuousConversion(a, channel); // Start continuous conversions
    }
    // Note: If conversion is neither 0 nor 1, function does nothing
}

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
uint32_t mic_readValue(adc_t a)
{
    if (a >= ADC_SIZE) return 0;    // Validate ADC index
    // Read and return the result from the ADC data register
    return adc_readData(a); 
}