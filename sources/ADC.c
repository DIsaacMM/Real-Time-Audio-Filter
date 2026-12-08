/**
 * @file ADC.c
 * @brief ADC peripheral driver for STM32F4xx microcontrollers
 * 
 * This file implements the initialization and control functions for the
 * Analog-to-Digital Converter (ADC) peripheral.
 *
 * @authors David Mijares
 */

#include "ADC.h"

ADC_TypeDef* adc[ADC_SIZE] = {ADC1, ADC2, ADC3};



/**
 * @brief Initializes one ADC peripheral.
 *
 * Enables the clock for the selected ADC, configures the common prescaler
 * (PCLK2 / 4), and sets CR1/CR2 to their default state.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return No return value
 */
void adc_init(adc_t a)
{
    
    if(a >= ADC_SIZE) return;                 // Validate adc index range   

    
    // Configure the common ADC prescaler (shared by ADC1, ADC2 and ADC3).
    // ADC clock must not exceed 36 MHz on STM32F407.
    // With PCLK2 = 84 MHz, ADCPRE = 01 -> PCLK2 / 4 = 21 MHz (safe).
    ADC->CCR &= ~ADC_CCR_ADCPRE;      // Clear ADCPRE bits
    ADC->CCR |=  ADC_CCR_ADCPRE_0;    // ADCPRE = 01 -> PCLK2 / 4


    switch (a)
    {
    case 0: // Case for initializing ADC1
        // Initialize ADC Clocks
        // Enable the clock for ADC1 in the APB2 peripheral bus
        // Without this clock, ADC registers cannot be accessed
        RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;         
        break;

    case 1: // Case for initializing ADC2
        // Initialize ADC Clocks
        // Enable the clock for ADC2 in the APB2 peripheral bus
        // Without this clock, ADC registers cannot be accessed
        RCC->APB2ENR |= RCC_APB2ENR_ADC2EN;
        break;    

    case 2: // Case for initializing ADC3
        // Initialize ADC Clocks
        // Enable the clock for ADC2 in the APB2 peripheral bus
        // Without this clock, ADC registers cannot be accessed
        RCC->APB2ENR |= RCC_APB2ENR_ADC3EN;    
        break;

    default:
        break;
    }
    

    // Configure ADC Control Registers to their default states
    
    // CR1 (Control Register 1) = 0x00000000
    // This configures: resolution = 12 bits, analog watchdog disabled, 
    // scan mode disabled, interrupt flags cleared, and AWDCH = 00000 (channel 0 selected for watchdog)
    adc[a]->CR1 = 0; // Control Register 1 set to ADC analog input channel 0 
    
    // CR2 (Control Register 2) = 0x00000000
    // This configures: continuous conversion disabled, DMA disabled, 
    // data alignment = right-aligned, software trigger disabled, ADC disabled
    adc[a]->CR2 = 0; // Control Register 2 set to disable conversion mode
}

/**
 * @brief Enables the selected ADC peripheral for conversions.
 *
 * Sets the ADON (ADC ON) bit to power up the ADC and waits for the
 * stabilization time (tSTAB) required before the first conversion.
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return No return value
 */
void adc_enableADC(adc_t a)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index range

    // Set the ADON (ADC ON) bit in CR2.
    // This powers up the ADC and enables it to perform conversions.
    adc[a]->CR2 |= ADC_CR2_ADON;

    // Wait for the stabilization time (tSTAB).
    // After the first ADON, the ADC needs a short delay before conversions
    // are reliable. A simple busy-wait loop (~3-5 us) is enough.
    // Adjust the loop count based on your SystemCoreClock if needed.
    for (volatile uint32_t i = 0; i < 1000; i++)
    {
        __NOP();   // No-operation: prevents the compiler from optimizing the loop away
    }
}

/**
 * @brief Configures a regular ADC channel
 *
 * Selects a valid external ADC channel (0-15) and configures it as the
 * first (and only) channel in the regular conversion sequence.
 * Internal channels (16-18) are intentionally excluded.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external channel number to be configured (0 to 15)
 * @return No return value
 */

void adc_setChannel(adc_t a, uint8_t channel)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index range
    
    if(channel > 15)    return;  // Validate channel range (0-15)


    // Configure the 1st conversion in the regular sequence (SQ1)
    // SQ1 bits are located in SQR3 register at positions 0-4 (5 bits total)
    // Clear existing bits to remove any previously configured channel
    adc[a]->SQR3 &= ~(31 << 0);       // 31 = 0x1F = binary 11111 - clears bits 0-4
    
    // Set the new channel number in the cleared bits
    // The channel number is placed in bits 0-4 of SQR3
    adc[a]->SQR3 |= (channel << 0);   // Configure new channel in the SQ1 field

    // Configure the length of the regular sequence (L bits in SQR1)
    // L bits are located in SQR1 register at positions 20-23 (4 bits total)
    // 0000 = 1 conversion, 0001 = 2 conversions, ... 1111 = 16 conversions
    
    // Clear the existing sequence length configuration
    adc[a]->SQR1 &= ~(15 << 20);  // 15 = 0x0F = binary 1111 - clears bits 20-23
    
}

/**
 * @brief Configures an injected ADC channel
 *
 * Selects a valid external injected ADC channel (0-15) and configures it
 * as the only channel in the injected conversion sequence (JL = 0).
 * Internal channels (16-18) are intentionally excluded.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external injected channel number to be configured (0 to 15)
 * @return No return value
 */
void setInjectedChannel(adc_t a, uint8_t channel)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index range
    
    if(channel > 15)    return;  // Validate channel range (0-15)

    // Configure JSQ4 (4th conversion in injected sequence)
    // When JL=0 (only 1 conversion), the ADC uses only JSQ4
    // JSQ4 bits are located in JSQR register at positions 15-19 (5 bits)
    
    // Clear the existing JSQ4 configuration (bits 15-19)
    adc[a]->JSQR &= ~(31 << 15);       // 31 = 0x1F (5 bits) - clears bits 15-19 for JSQ4
    
    // Write the new channel number into JSQ4 field
    adc[a]->JSQR |= (channel << 15);   // Place channel number in bits 15-19

    // Configure the injected sequence length (JL bits in JSQR)
    // JL bits are located in JSQR register at positions 20-21 (2 bits total)
    // JL = 00 : 1 conversion, 01: 2 conversions, 10: 3 conversions, 11: 4 conversions
    
    // Clear the existing JL configuration (bits 20-21)
    adc[a]->JSQR &= ~(3 << 20);   // 3 = 0b11 (2 bits) - clears bits 20-21
    
}

/**
 * @brief Starts a single conversion on the configured regular channel
 *
 * Begins a single ADC conversion on the selected ADC. The hardware
 * automatically sets the status flags when the conversion starts (STRT)
 * and when it completes (EOC).
 *
 * @param a ADC index (adc1, adc2, adc3)
 * @return No return value
 */
void adc_startSingleConversion(adc_t a)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index range
    // Ensure the ADC is enabled before attempting a conversion
    // If the ADC is not enabled, the conversion will not start
    adc_enableADC(a);                // Enable ADC for conversions

    // Start the conversion for the regular channel by setting SWSTART bit
    // SWSTART = Software START - this triggers the ADC to begin conversion
    // The hardware automatically clears this bit after the conversion starts
    adc[a]->CR2 |= ADC_CR2_SWSTART;   // Set SWSTART bit to start conversion
    // Note: The status flags (STRT and EOC) are automatically set by hardware
    // STRT indicates conversion has started, EOC indicates conversion is complete
}

/**
 * @brief Starts continuous conversion mode on a regular channel
 *
 * Configures the selected channel and enables continuous conversion mode.
 * The ADC will automatically restart a new conversion immediately after
 * each conversion completes, until continuous mode is disabled.
 *
 * @param a       ADC index (adc1, adc2, adc3)
 * @param channel ADC external channel number to be converted continuously (0 to 15)
 * @return No return value
 */
void adc_startContinuousConversion(adc_t a, uint8_t channel)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index range

    // Configure the regular channel sequence (SQ1 in SQR3, L = 0).
    adc_setChannel(a, channel);

    // Enable continuous conversion mode by setting the CONT bit in CR2.
    // CONT = 1: the ADC re-triggers itself after each conversion.
    // CONT = 0 (default): the ADC stops after each conversion.
    adc[a]->CR2 |= ADC_CR2_CONT;

    // Start the first conversion. After it completes, the ADC will
    // continue converting automatically without further software triggers.
    adc_startSingleConversion(a);
}

/**
 * @brief Configures and starts injected channel conversion using external triggers
 * 
 * This function shall configure the ADC to trigger conversion of injected
 * channels based on external events such as timer events or EXTI lines.
 * 
 * @param a             ADC index (adc1, adc2, adc3)
 * 
 * @param triggerSource The external event source to trigger the conversion (0 to 15)
 *        - 0000: Timer 1 CC4 event      - 1000: Timer 4 CC3 event
 *        - 0001: Timer 1 TRGO event     - 1001: Timer 4 TRGO event
 *        - 0010: Timer 2 CC1 event      - 1010: Timer 5 CC4 event
 *        - 0011: Timer 2 TRGO event     - 1011: Timer 5 TRGO event
 *        - 0100: Timer 3 CC2 event      - 1111: EXTI line15
 *        - 0101: Timer 3 CC4 event      - Others: Reserved
 *        - 0110: Timer 4 CC1 event
 *        - 0111: Timer 4 CC2 event
 * @param triggerEdge The polarity of the external trigger (0 to 3)
 *        - 00: Trigger detection disabled
 *        - 01: Trigger detection on rising edge
 *        - 10: Trigger detection on falling edge
 *        - 11: Trigger detection on both rising and falling edges
 * @return No return value
 * 
 */

void adc_startInjectedConversion(adc_t a, uint8_t triggerSource, uint8_t triggerEdge)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index range

    // Validate the trigger source parameter
    // JEXTSEL is 4 bits, so valid range is 0 to 15
    if(triggerSource > 15)  return;  // Invalid trigger source - exit without configuring
    
    // Validate the trigger edge/polarity parameter
    // JEXTEN is 2 bits, so valid range is 0 to 3
    if(triggerEdge > 3) return;  // Invalid trigger edge configuration - exit


    // Enable the ADC peripheral before configuring external triggers
    adc_enableADC(a);
    
    // Clear existing external trigger configuration for injected channels
    // JEXTSEL bits 16-19 (4 bits) - selects which external event triggers conversion
    adc[a]->CR2 &= ~(15 << 16); // Clear JEXTSEL bits 16-19 (15 = 0b1111 = 4 bits)
    
    // JEXTEN bits 20-21 (2 bits) - enables trigger and selects polarity
    adc[a]->CR2 &= ~(3 << 20);    // Clear JEXTEN bits 20-21 (3 = 0b11 = 2 bits)
    
    // Configure external trigger source (JEXTSEL[3:0] bits 16-19)
    // Valid trigger sources include:
    // 0000: Timer 1 CC4 event         1000: Timer 4 CC3 event
    // 0001: Timer 1 TRGO event        1001: Timer 4 TRGO event
    // 0010: Timer 2 CC1 event         1010: Timer 5 CC4 event
    // 0011: Timer 2 TRGO event        1011: Timer 5 TRGO event
    // 0100: Timer 3 CC2 event         1100-1110: Reserved
    // 0101: Timer 3 CC4 event         1111: EXTI line15
    // 0110: Timer 4 CC1 event
    // 0111: Timer 4 CC2 event
    adc[a]->CR2 |= (triggerSource << 16);   // Write trigger source to JEXTSEL bits 16-19
    
    // Configure external trigger polarity/edge (JEXTEN[1:0] bits 20-21)
    // 00: Trigger detection disabled (no external trigger)
    // 01: Trigger detection on rising edge (0->1 transition)
    // 10: Trigger detection on falling edge (1->0 transition)
    // 11: Trigger detection on both rising and falling edges
    adc[a]->CR2 |= (triggerEdge << 20);     // Write polarity configuration to JEXTEN bits 20-21
    
    // Note: No software trigger (JSWSTART) is used here
    // The conversion will start automatically when the selected external event occurs
}

/**
 * @brief Reads the result of the last regular conversion
 * 
 * This function shall return the digital value corresponding to the
 * analog input from the most recent regular channel conversion.
 * 
 * @param a ADC index (adc1, adc2, adc3)
 * @return uint32_t The digital conversion result (0-4095 for 12-bit resolution)
 * 
 */
uint32_t adc_readData(adc_t a)
{
    if (a >= ADC_SIZE) return 0;

    // Wait for the End Of Conversion (EOC) flag to be set by hardware
    // EOC flag indicates that the conversion is complete and data is ready
    // The while loop continues as long as EOC is 0 (conversion in progress)
    while(!(adc[a]->SR & ADC_SR_EOC));  // Busy-wait until conversion completes
    
    // Read the conversion result from the Data Register (DR)
    // Reading DR automatically clears the EOC flag
    // DR contains the 12-bit (or configured resolution) digital value
    // The value is right-aligned by default (range 0-4095 for 12-bit mode)
    return adc[a]->DR; 
}

/**
 * @brief Reads the result of the last injected channel conversion
 * 
 * This function shall return the digital value for the injected channel
 * that was configured. For JL=0 configuration, the result is stored in JDR4.
 * 
 * @param a ADC index (adc1, adc2, adc3)
 * @return uint32_t The digital conversion result from the injected channel
 * 
 */
uint32_t adc_readInjectedChannelData(adc_t a)
{
    if (a >= ADC_SIZE) return 0;

    // Wait for the Injected End Of Conversion (JEOC) flag
    // JEOC is set by hardware when an injected channel conversion completes
    // This ensures we don't read old data before a new conversion finishes
    while(!(adc[a]->SR & ADC_SR_JEOC));  // Wait for injected conversion to complete

    
    // Read the injected data register for channel 4 (JDR4)
    // When JL=0 (single conversion configured in setInjectedChannel()),
    // the ADC stores the result in JDR4 (not JDR1, JDR2, or JDR3)
    // This register contains the 12-bit (or configured resolution) digital value
    return adc[a]->JDR4; 
}

/**
 * @brief Configures the ADC to use DMA for data transfer.
 *
 * Enables the DMA request and continuous DMA request bits in CR2, and
 * configures the DMA stream to move data from the ADC data register (DR)
 * to the given memory buffer. The DMA stream/channel is selected
 * automatically based on the ADC index.
 *
 * @param a      ADC index (adc1, adc2, adc3)
 * @param buffer Pointer to the memory buffer where samples will be stored
 * @param size   Number of samples in the buffer
 * @return No return value
 *
 * @note ADC1 -> DMA2 Stream 0, Channel 0
 *       ADC2 -> DMA2 Stream 2, Channel 1   
 *       ADC3 -> DMA2 Stream 0, Channel 2
 */
void adc_configDMA(adc_t a, uint16_t *buffer, uint16_t size)
{
    if (a >= ADC_SIZE) return;   // Validate ADC index

    uint8_t stream;
    uint8_t channel;

    // Select the DMA stream and channel based on the ADC index.
    switch (a)
    {
    case adc1:
        stream  = 0;   // DMA2 Stream 0
        channel = 0;   // Channel 0
        break;

    case adc2:
        stream  = 2;   // DMA2 Stream 2
        channel = 1;   // Channel 1
        break;

    case adc3:
        stream  = 0;   // DMA2 Stream 0 (or Stream 1)
        channel = 2;   // Channel 2
        break;

    default:
        return;
    }

    // Enable the DMA2 clock (ADC1/2/3 are all served by DMA2). Without it the
    // stream registers ignore writes and the DMA never runs.
    dma_init(DMA_2);

    // Configure the DMA stream for this ADC.
    // Direction: peripheral -> memory, circular mode, memory increment,
    // 16-bit data size, high priority.
    dma_config_stream(DMA_2, stream, channel,
                      (uint32_t)&adc[a]->DR,   // Peripheral address (ADC data register)
                      (uint32_t)buffer,        // Memory address (sample buffer)
                      size,                    // Number of transfers
                      0,                       // Direction: P -> M
                      1,                       // Circular mode
                      1,                       // Memory increment
                      0,                       // Peripheral increment (no)
                      1,                       // Peripheral size: 16-bit
                      1,                       // Memory size: 16-bit
                      2);                      // Priority: high

    // Enable DMA requests in the ADC.
    // DMA bit: allows the ADC to request DMA transfers.
    // DDS bit: keeps DMA requests enabled after each conversion,
    //          so the stream runs continuously.
    adc[a]->CR2 |= ADC_CR2_DMA | ADC_CR2_DDS;
}