/**
 * @file ADC.h
 * @brief ADC peripheral driver header file for STM32F4xx microcontrollers
 *
 * This file contains the function prototypes, type definitions, and constants
 * for the Analog-to-Digital Converter (ADC) peripheral driver.
 *
 * @authors David Mijares
 */

#ifndef ADC_H
#define ADC_H

#include <stdint.h>
#include "stm32f4xx.h"
#include "DMA.h"

/**
 * @brief ADC index enumeration.
 *
 * Used to select one of the three ADC peripherals available on the STM32F4.
 * The 'adc' array (defined in ADC.c) maps each index to its peripheral base address.
 */
typedef enum adc
{
    adc1 = 0,
    adc2 = 1,
    adc3 = 2,
    ADC_SIZE = 3
} adc_t;

/**
 * @brief Global array of pointers to the ADC peripherals.
 *
 * Initialized statically in ADC.c as { ADC1, ADC2, ADC3 }.
 * Allows indexed access to each ADC (adc[0], adc[1], adc[2]).
 */
extern ADC_TypeDef* adc[ADC_SIZE];

/**
 * @brief Initializes one ADC peripheral.
 *
 * Enables the clock for the selected ADC, configures the common prescaler
 * (PCLK2 / 4), and sets CR1/CR2 to their default state (12-bit resolution,
 * single conversion, right-aligned, ADC disabled).
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return No return value
 *
 * @implements FR-1: The system shall enable clocking and configure all ADC
 *                   peripherals to a default state.
 */
void adc_init(adc_t a);

/**
 * @brief Enables the selected ADC peripheral for conversions.
 *
 * Sets the ADON bit and waits for the stabilization time (tSTAB) required
 * before the first conversion.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return No return value
 */
void adc_enableADC(adc_t a);

/**
 * @brief Configures a regular ADC channel.
 *
 * Selects a valid external ADC channel (0-15) and configures it as the first
 * (and only) channel in the regular conversion sequence (SQ1, L = 0).
 * Internal channels (16-18) are intentionally excluded.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external channel number to be configured (0 to 15)
 * @return No return value
 *
 * @implements FR-3: The system shall allow selection of valid channels.
 */
void adc_setChannel(adc_t a, uint8_t channel);

/**
 * @brief Configures an injected ADC channel.
 *
 * Selects a valid external injected ADC channel (0-15) and configures it as
 * the only channel in the injected sequence (JSQ4, JL = 0).
 * Internal channels (16-18) are intentionally excluded.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external injected channel number to be configured (0 to 15)
 * @return No return value
 *
 * @implements FR-4: The system shall allow selection of valid injected channels.
 */
void setInjectedChannel(adc_t a, uint8_t channel);

/**
 * @brief Starts a single conversion on the configured regular channel.
 *
 * Enables the ADC and sets SWSTART to begin a single conversion. The hardware
 * automatically sets STRT when the conversion starts and EOC when it completes.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return No return value
 *
 * @implements FR-5: The system shall begin conversion and set status flags.
 */
void adc_startSingleConversion(adc_t a);

/**
 * @brief Starts continuous conversion mode on a regular channel.
 *
 * Configures the selected channel, enables continuous mode (CONT = 1) and
 * starts the first conversion. The ADC then re-triggers itself automatically
 * after each conversion until continuous mode is disabled.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external channel number to be converted continuously (0 to 15)
 * @return No return value
 *
 * @implements FR-6: The system shall repeatedly convert input signals until stopped.
 */
void adc_startContinuousConversion(adc_t a, uint8_t channel);

/**
 * @brief Configures injected channel conversion using external triggers.
 *
 * Configures the ADC to trigger conversion of the injected channel based on
 * external events (timer events or EXTI lines). The injected channel itself
 * must be configured beforehand with setInjectedChannel().
 *
 * @param a             ADC index (adc1, adc2, adc3)
 * @param triggerSource External event source (0 to 15). JEXTSEL field.
 * @param triggerEdge   Trigger polarity (0 to 3). JEXTEN field.
 * @return No return value
 *
 * @implements FR-7: The system shall trigger conversion based on external events.
 */
void adc_startInjectedConversion(adc_t a, uint8_t triggerSource, uint8_t triggerEdge);

/**
 * @brief Reads the result of the last regular conversion.
 *
 * Waits for the EOC flag and returns the digital value from the most recent
 * regular channel conversion. Reading DR clears EOC automatically.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return uint32_t The digital conversion result (0-4095 for 12-bit resolution),
 *         or 0 if the ADC index is invalid.
 *
 * @implements FR-8: The system shall return the digital value corresponding
 *                   to the analog input.
 */
uint32_t adc_readData(adc_t a);

/**
 * @brief Reads the result of the last injected channel conversion.
 *
 * Waits for the JEOC flag and returns the digital value from the injected
 * channel configured with setInjectedChannel(). For JL = 0 (single injected
 * conversion), the result is stored in JDR4. Reading JDR4 clears JEOC.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return uint32_t The injected conversion result, or 0 if the index is invalid.
 *
 * @implements FR-9: The system shall return the digital value for the
 *                   specified injected channel.
 */
uint32_t adc_readInjectedChannelData(adc_t a);

/**
 * @brief Configures the ADC to use DMA for data transfer.
 *
 * Enables the DMA request and continuous DMA request bits in CR2, and
 * configures the DMA stream to move data from the ADC data register (DR)
 * to the given memory buffer.
 *
 * @param a      ADC index (adc1, adc2, adc3)
 * @param buffer Pointer to the memory buffer where samples will be stored
 * @param size   Number of samples in the buffer
 * @return No return value
 */
void adc_configDMA(adc_t a, uint16_t *buffer, uint16_t size);



#endif /* ADC_H */