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

/* Internal state for DMA-based capture */
static uint16_t *mic_buffer     = NULL;         // Pointer to the circular buffer that fills the DMA
static uint16_t  mic_block_size = 0;            // Size of a buffer half (the block that will be processed each time)
static adc_t     mic_adc        = adc1;         // ADC used for the microphone
static volatile bool mic_half_ready = false;    // Flags that the DMA interruptions will use when a buffer half is ready
static volatile bool mic_full_ready = false;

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

/**
 * @brief Initializes the microphone for DMA-based audio capture.
 *
 * Configures the GPIO pin as analog input, initializes the ADC,
 * selects the regular channel, enables the external trigger
 * (TIM2 TRGO, rising edge), powers up the ADC, and configures
 * the DMA stream in circular mode using `adc_configDMA`.
 *
 * The buffer must be sized `2 * block_size`: the DMA fills one half
 * while the other half is being processed (ping-pong scheme).
 *
 * @param a          ADC index (adc1, adc2, adc3)
 * @param channel    ADC channel connected to the microphone (0 to 15)
 * @param p          GPIO port of the analog pin
 * @param pin        GPIO pin number
 * @param buffer     Destination buffer (uint16_t array of 2 * block_size)
 * @param block_size Number of samples per half-buffer
 *
 * @note TIM2 must already be configured to generate a TRGO update
 *       event at the desired sampling frequency.
 * @note Continuous conversion mode is explicitly disabled so that
 *       each ADC conversion is triggered by the timer.
 */
void mic_initDMA(adc_t a, uint8_t channel, port_t p, uint8_t pin,
                 uint16_t *buffer, uint16_t block_size)
{
    if (a >= ADC_SIZE) return;
    if (channel > 15) return;
    if (buffer == NULL || block_size == 0) return;

    /* 1. Configure the GPIO pin as analog input (MODER = 11) */
    gpio_setPinMode(p, pin, 3);

    /* 2. Initialize the ADC peripheral to default state */
    adc_init(a);

    /* 3. Select the regular channel (SQ1 in SQR3, L = 0) */
    adc_setChannel(a, channel);

    /* 4. Disable continuous mode: one conversion per timer trigger */
    adc[a]->CR2 &= ~ADC_CR2_CONT;

    /* 5. Configure external trigger: TIM2 TRGO, rising edge
     *    EXTSEL = 0011 (TIM2 TRGO)  -> bits 24-27
     *    EXTEN  = 01   (rising edge) -> bits 28-29
     */
    adc[a]->CR2 &= ~(15U << 24);
    adc[a]->CR2 |=  (6U  << 24);   /* EXTSEL = 0110 = TIM2 TRGO (0011 seria TIM2 CC2) */
    adc[a]->CR2 &= ~(3U  << 28);
    adc[a]->CR2 |=  (1U  << 28);

    /* 6. Power up the ADC and wait for stabilization */
    adc_enableADC(a);

    /* 7. Configure the DMA stream in circular mode (2 * block_size samples) */
    adc_configDMA(a, buffer, 2 * block_size);

    /* 8. Store state for the other mic_* functions */
    mic_buffer     = buffer;
    mic_block_size = block_size;
    mic_adc        = a;
    mic_half_ready = false;
    mic_full_ready = false;
}

/**
 * @brief Starts DMA-based audio capture from the microphone.
 *
 * Enables the half-transfer and transfer-complete interrupts
 * for the DMA stream, starts the DMA stream, and finally starts
 * the timer that triggers the ADC conversions.
 *
 * The order is important: the DMA must be armed and its
 * interrupts enabled before the first timer trigger arrives,
 * otherwise the first samples will be lost.
 *
 * @param a ADC index (adc1, adc2, adc3). Must match the one used
 *          in mic_initDMA().
 * @return No return value
 *
 * @note mic_initDMA() must be called before this function.
 * @note TIM2 must already be configured with MMS = 010 (update
 *       event as TRGO) and its PSC/ARR set to the sampling rate.
 * @note Uses DMA2 Stream 0, which is the fixed mapping for ADC1
 *       in `adc_configDMA`.
 */
void mic_startDMA(adc_t a)
{
    if (a >= ADC_SIZE) return;
    if (mic_buffer == NULL || mic_block_size == 0) return;

    /* 1. Clear any stale flags */
    mic_half_ready = false;
    mic_full_ready = false;

    /* 2. Enable HT and TC interrupts (and NVIC line) for DMA2 Stream 0 */
    dma_enableInterrupts(DMA_2, 0);

    /* 3. Start the DMA stream (EN = 1) */
    dma_start(DMA_2, 0);

    /* 4. Start the timer that triggers the ADC (TIM2) */
    TIM[TIM_2]->CR1 |= (1U << 0);   // CEN
}

/**
 * @brief DMA2 Stream 0 interrupt handler for microphone capture.
 *
 * This ISR is triggered when the DMA finishes filling either half
 * of the circular buffer. It only sets the corresponding software
 * flag and clears the hardware interrupt flag. The actual audio
 * processing must be done in the main loop.
 */
void DMA2_Stream0_IRQHandler(void)
{
    /* Check if Half-Transfer interrupt is pending */
    if (DMA2->LISR & (1U << 4))   // HTIF0 is bit 4 in LISR
    {
        mic_half_ready = true;
        DMA2->LIFCR |= (1U << 4); // Clear HTIF0 (write 1 to clear)
    }

    /* Check if Transfer-Complete interrupt is pending */
    if (DMA2->LISR & (1U << 5))   // TCIF0 is bit 5 in LISR
    {
        mic_full_ready = true;
        DMA2->LIFCR |= (1U << 5); // Clear TCIF0 (write 1 to clear)
    }
}

/**
 * @brief Returns the pointer to the DMA capture buffer.
 *
 * The buffer contains `2 * block_size` samples. The first half
 * (`buffer[0]` to `buffer[block_size-1]`) is filled first, then
 * the second half (`buffer[block_size]` to `buffer[2*block_size-1]`).
 *
 * @return Pointer to the buffer, or NULL if mic_initDMA() has not
 *         been called.
 */
uint16_t* mic_getBuffer(void)
{
    return mic_buffer;
}

/**
 * @brief Returns the size of one processing block.
 *
 * This is the number of samples in one half of the DMA buffer.
 * When mic_isHalfReady() or mic_isFullReady() returns true,
 * exactly this many samples are ready to be processed.
 *
 * @return Number of samples per half-buffer, or 0 if
 *         mic_initDMA() has not been called.
 */
uint16_t mic_getBlockSize(void)
{
    return mic_block_size;
}

/**
 * @brief Checks if the first half of the buffer is ready.
 *
 * The flag is set by the DMA2 Stream 0 interrupt handler when
 * a half-transfer event occurs. It is cleared automatically
 * by this function after reading it.
 *
 * @return true if the first half is ready, false otherwise.
 */
bool mic_isHalfReady(void)
{
    if (mic_half_ready)
    {
        mic_half_ready = false;
        return true;
    }
    return false;
}

/**
 * @brief Checks if the second half of the buffer is ready.
 *
 * The flag is set by the DMA2 Stream 0 interrupt handler when
 * a transfer-complete event occurs. It is cleared automatically
 * by this function after reading it.
 *
 * @return true if the second half is ready, false otherwise.
 */
bool mic_isFullReady(void)
{
    if (mic_full_ready)
    {
        mic_full_ready = false;
        return true;
    }
    return false;
}

/**
 * @brief Stops DMA-based audio capture.
 *
 * Stops the timer that triggers the ADC, stops the DMA stream,
 * and disables the ADC DMA requests. After this call, the
 * microphone will not produce new samples until mic_startDMA()
 * is called again.
 *
 * @param a ADC index (adc1, adc2, adc3). Must match the one used
 *          in mic_initDMA().
 * @return No return value.
 */
void mic_stopDMA(adc_t a)
{
    if (a >= ADC_SIZE) return;

    /* 1. Stop the timer that triggers the ADC */
    TIM[TIM_2]->CR1 &= ~(1U << 0);          // CEN = 0

    /* 2. Stop the DMA stream */
    dma_stop(DMA_2, 0);

    /* 3. Disable ADC DMA requests */
    adc[a]->CR2 &= ~(ADC_CR2_DMA | ADC_CR2_DDS);

    /* 4. Clear flags */
    mic_half_ready = false;
    mic_full_ready = false;
}