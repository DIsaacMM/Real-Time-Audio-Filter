/**
 * @file I2S.c
 * @brief I2S peripheral driver for STM32F4xx microcontrollers
 *
 * @authors David Mijares
 */

 #include "I2S.h"

/**
 * @brief Configures the PLLI2S to generate the audio clock (MCLK).
 *
 * Assumes HSE = 8 MHz (typical for STM32F4 Discovery).
 * Target MCLK = 12.288 MHz for 48 kHz sampling rate.
 *
 * @return No return value
 */
void i2s_pll_init(void)
{
    // 1. Disable the PLLI2S before configuring it (mandatory)
    RCC->CR &= ~RCC_CR_PLLI2SON;
    while (RCC->CR & RCC_CR_PLLI2SON); // Wait until it is fully disabled

    // 2. Configure the multiplication and division factors
    // Note: In the F407, PLLI2S uses the same PLLM as the main PLL.
    // Assuming the main PLL is set for 168 MHz (PLLM = 8), 
    // VCO input = 8 MHz / 8 = 1 MHz.
    
    // Clear previous configuration bits
    RCC->PLLI2SCFGR &= ~(RCC_PLLI2SCFGR_PLLI2SN | RCC_PLLI2SCFGR_PLLI2SR);
    
    // Set PLLI2SN = 192 and PLLI2SR = 6
    // f(VCO) = 1 MHz * 192 = 192 MHz
    // f(I2SCLK) = 192 MHz / 6 = 32 MHz
    // (The I2S peripheral will divide this internally to get the final MCLK)
    RCC->PLLI2SCFGR |= (192 << RCC_PLLI2SCFGR_PLLI2SN_Pos);
    RCC->PLLI2SCFGR |= (6 << RCC_PLLI2SCFGR_PLLI2SR_Pos);

    // 3. Enable the PLLI2S
    RCC->CR |= RCC_CR_PLLI2SON;

    // 4. Wait for the PLLI2S to lock (stabilize)
    while (!(RCC->CR & RCC_CR_PLLI2SRDY));
}


/**
 * @brief Initializes the I2S3 peripheral in Master Transmit mode.
 *
 * Configures the GPIO pins (PA4, PC7, PC10, PC12) as Alternate Function 6,
 * enables the SPI3 clock, and sets up the I2S registers for 16-bit audio.
 *
 * @note The pins are hardwired to the CS43L22 codec on the STM32F4-Discovery board.
 *       - PA4  -> WS (Word Select)
 *       - PC7  -> MCLK (Master Clock)
 *       - PC10 -> SCK (Serial Clock)
 *       - PC12 -> SD (Serial Data)
 *       For this reason, the SPI3 peripheral (I2S3) is the only valid choice
 *       to drive the onboard audio jack.
 *
 * @return No return value
 */
void i2s_init(void)
{
    // =========================================================
    // 1. GPIO CONFIGURATION (using the custom GPIO driver)
    // =========================================================
    
    // Initialize GPIO ports A and C (enables their clocks)
    gpio_initPort(A); 
    gpio_initPort(C);

    // Configure pins as Alternate Function 6 (AF6) for I2S3
    // PA4 (WS - Word Select)
    gpio_setAlternateFunction(A, 4, 6);
    
    // PC7 (MCK - Master Clock)
    gpio_setAlternateFunction(C, 7, 6);
    
    // PC10 (SCK - Serial Clock)
    gpio_setAlternateFunction(C, 10, 6);
    
    // PC12 (SD - Serial Data)
    gpio_setAlternateFunction(C, 12, 6);

    // =========================================================
    // 2. SPI3 CONFIGURATION IN I2S MODE
    // =========================================================

    // Enable clock for SPI3
    RCC->APB1ENR |= RCC_APB1ENR_SPI3EN;

    // Disable SPI3 before configuring it
    SPI3->CR1 &= ~SPI_CR1_SPE;

    // Clear configuration registers
    SPI3->I2SCFGR = 0;
    SPI3->I2SPR   = 0;

    // --- I2SCFGR Register (I2S mode, Master, Transmitter, 16 bits) ---
    SPI3->I2SCFGR |= (1 << SPI_I2SCFGR_I2SMOD_Pos); // I2S mode
    SPI3->I2SCFGR |= (2 << SPI_I2SCFGR_I2SCFG_Pos); // Master TX
    SPI3->I2SCFGR |= (0 << SPI_I2SCFGR_I2SSTD_Pos); // I2S Philips standard
    SPI3->I2SCFGR |= (0 << SPI_I2SCFGR_DATLEN_Pos); // 16-bit data
    SPI3->I2SCFGR |= (0 << SPI_I2SCFGR_CHLEN_Pos);  // 16-bit channel

    // --- I2SPR Register (Prescalers and MCLK) ---
    // fs = I2SCLK / (256 * (2*I2SDIV + ODD)), con I2SCLK = 32 MHz (PLLI2S):
    //   I2SDIV = 7, ODD = 1 -> 32e6 / (256 * 15) = 8333.33 Hz  (= 100 kHz del ADC / 12)
    //   (con I2SDIV = 6, ODD = 0 daba 10416.67 Hz, no 48 kHz)
    SPI3->I2SPR |= (7 << SPI_I2SPR_I2SDIV_Pos); // I2SDIV = 7
    SPI3->I2SPR |= (1 << SPI_I2SPR_ODD_Pos);    // ODD = 1
    SPI3->I2SPR |= (1 << SPI_I2SPR_MCKOE_Pos);  // MCKOE = 1 (Enable MCLK output)

    // Enable I2S (I2SE = 1)
    // Note: In the final DMA flow, you may want to move this to i2s_startDMA().
    SPI3->I2SCFGR |= SPI_I2SCFGR_I2SE;
}

/**
 * @brief Configures the DMA stream to transmit audio to the I2S.
 *
 * Sets up the DMA to move data from the specified memory buffer to the
 * I2S data register (SPI3->DR) in circular mode, so audio plays continuously.
 *
 * @param buffer Pointer to the audio sample buffer (16-bit samples).
 * @param size   Number of samples in the buffer.
 * @return No return value
 *
 * @note SPI3_TX uses DMA1, Stream 5, Channel 0 on the STM32F407.
 */
void i2s_configDMA(uint16_t *buffer, uint16_t size)
{
    // 1. Enable clock for DMA1 (SPI3_TX is connected to DMA1)
    dma_init(DMA_1);

    // 2. Configure the DMA stream for I2S transmission.
    //    Direction: Memory -> Peripheral
    //    Circular mode enabled, memory increment enabled
    //    16-bit data size, high priority.
    dma_config_stream(DMA_1, 5, 0,                   // DMA1, Stream 5, Channel 0
                      (uint32_t)&SPI3->DR,           // Peripheral address (I2S data register)
                      (uint32_t)buffer,              // Memory address (audio buffer)
                      size,                          // Number of transfers
                      1,                             // Direction: Memory -> Peripheral (M->P)
                      1,                             // Circular mode
                      1,                             // Memory increment
                      0,                             // Peripheral increment (no)
                      1,                             // Peripheral size: 16-bit
                      1,                             // Memory size: 16-bit
                      2);                            // Priority: high

    // 3. Enable DMA request in the I2S peripheral (SPI3)
    //    TXDMAEN bit enables the DMA request for transmission.
    SPI3->CR2 |= SPI_CR2_TXDMAEN;
}

/**
 * @brief Starts the DMA transmission to the I2S.
 *
 * Enables the DMA request, starts the DMA stream, and enables the I2S
 * peripheral so it begins sending data to the codec.
 *
 * @return No return value
 */
void i2s_startDMA(void)
{
    // 1. Ensure the DMA request is enabled in the SPI3 control register
    SPI3->CR2 |= SPI_CR2_TXDMAEN;

    // 2. Start the DMA stream (DMA1, Stream 5)
    dma_start(DMA_1, 5);

    // 3. Enable the I2S peripheral to start transmitting
    SPI3->I2SCFGR |= SPI_I2SCFGR_I2SE;
}

/**
 * @brief Stops the I2S transmission and DMA.
 *
 * Disables the DMA stream and the I2S peripheral.
 *
 * @return No return value
 */
void i2s_stop(void)
{
    // 1. Disable the I2S peripheral
    SPI3->I2SCFGR &= ~SPI_I2SCFGR_I2SE;

    // 2. Disable the DMA request in the SPI3 control register
    SPI3->CR2 &= ~SPI_CR2_TXDMAEN;

    // 3. Stop the DMA stream
    dma_stop(DMA_1, 5);
}