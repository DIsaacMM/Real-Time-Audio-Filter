/**
 * @file I2C.c
 * @brief I2C peripheral driver for STM32F411RE (Master mode, polling)
 *
 * This driver provides functions to initialize the I2C1 peripheral,
 * write/read data to/from I2C devices with or without register addressing.
 * All operations are blocking (polling) and do not use interrupts.
 *
 * @authors David Mijares
 */

#include "I2C.h"

I2C_TypeDef* i2c[I2C_SIZE] = {I2C1, I2C2, I2C3};

/**
 * @brief Calculate the CCR (Clock Control Register) value for a desired SCL frequency.
 * @param scl_freq_hz Desired SCL clock frequency in Hz (e.g., 100000 for 100 kHz).
 * @return Value to be written to the I2Cx->CCR register.
 * @note This formula is for standard mode (100 kHz) and fast mode (400 kHz)
 *       on STM32F4 devices. Assumes SystemCoreClock is correctly set.
 */
uint32_t i2c_calc_ccr(uint32_t scl_freq_hz)
{
    return (SystemCoreClock / 4) / (2 * scl_freq_hz);
}

/**
 * @brief Calculate the TRISE (Rise Time Register) value for a desired SCL frequency.
 * @param scl_freq_hz Desired SCL clock frequency in Hz (e.g., 100000 or 400000).
 * @return Value to be written to the I2Cx->TRISE register.
 * @note Uses I2C standard maximum rise times: 1000 ns for 100 kHz, 300 ns for 400 kHz.
 *       The formula is: TRISE = (max_rise_ns * SystemCoreClock / 1e9) + 1.
 */
uint32_t i2c_trise(uint32_t scl_freq_hz)
{
    uint32_t max_rise_ns;

    if (scl_freq_hz <= 100000)
    {
        max_rise_ns = 1000;   // Standard mode
    }
    else if (scl_freq_hz <= 400000)
    {
        max_rise_ns = 300;    // Fast mode
    }
    else
    {
        max_rise_ns = 120;    // Fast mode plus
    }

    // SystemCoreClock is typically in Hz
    // Convert to MHz first to avoid overflow
    uint32_t pclk_mhz = (SystemCoreClock / 4) / 1000000UL;

    // TRISE = (max_rise_ns * PCLK_MHz / 1000) + 1
    uint32_t trise = ((max_rise_ns * pclk_mhz) / 1000UL) + 1UL;

    return trise;
}

/**
 * @brief Initialize the I2C1 peripheral with default settings.
 * @details
 *   - Enables the clock for I2C1 (APB1 bus).
 *   - Resets CR1 and CR2 registers.
 *   - Sets CCR and TRISE based on the macro SLC_FREQ (Hz).
 *   - Disables all I2C interrupts (event, buffer, error).
 *   - Enables the I2C peripheral.
 *
 * @note The macro SLC_FREQ must be defined (e.g., 100000) in I2C.h or build settings.
 *       SystemCoreClock must be up-to-date (call SystemCoreClockUpdate() before).
 */
void i2c_init(i2c_t i)
{
    
    if (i >= I2C_SIZE) return; // Validación

    // Habilitar el reloj correcto en APB1 (bits 21, 22 y 23 para I2C1, I2C2, I2C3)
    switch(i)
    {
        case i2c1: 
            RCC->APB1ENR |= RCC_APB1ENR_I2C1EN; 
            break;
        
            case i2c2: 
            RCC->APB1ENR |= RCC_APB1ENR_I2C2EN; 
            break;
        
            case i2c3: 
            RCC->APB1ENR |= RCC_APB1ENR_I2C3EN; 
            break;
        default: 
            break;
    }

    // Default state: clear control registers
    i2c[i]->CR1 = 0;
    i2c[i]->CR2 = 0;

    // Set clock speed and rise time
    i2c[i]->CCR   = i2c_calc_ccr(SLC_FREQ);
    i2c[i]->TRISE = i2c_trise(SLC_FREQ);

    // Disable all interrupts (ITEVTEN, ITBUFEN, ITERREN)
    i2c[i]->CR2 &= ~(I2C_CR2_ITEVTEN | I2C_CR2_ITBUFEN | I2C_CR2_ITERREN);

    // Enable the I2C peripheral
    i2c[i]->CR1 |= I2C_CR1_PE;
}

/**
 * @brief Write multiple bytes to a specific register of an I2C device.
 * @param device_address   7-bit I2C device address.
 * @param register_address Internal register address on the device.
 * @param data             Pointer to the data bytes to be written.
 * @param len              Number of bytes to write.
 *
 * @details Sequence:
 *   - START condition
 *   - Send device address + write bit (0)
 *   - Wait for ADDR flag, clear it by reading SR1 & SR2
 *   - Send register address
 *   - Send each data byte (waiting for TXE after each)
 *   - STOP condition
 *
 * @note This function is blocking and does not implement timeouts or error handling.
 */
void i2c_writeRegDevice(i2c_t i, uint8_t device_address, uint8_t register_address, uint8_t *data, uint32_t len)
{
    if (i >= I2C_SIZE) return; // Validación

    while (i2c[i]->SR2 & I2C_SR2_BUSY);

    // START
    i2c[i]->CR1 |= I2C_CR1_START;
    while (!(i2c[i]->SR1 & I2C_SR1_SB));

    // ADDRESS + WRITE
    i2c[i]->DR = (device_address << 1);
    while (!(i2c[i]->SR1 & I2C_SR1_ADDR));

    // CLEAR ADDR
    (void)i2c[i]->SR1;
    (void)i2c[i]->SR2;

    // REGISTER
    i2c[i]->DR = register_address;
    while (!(i2c[i]->SR1 & I2C_SR1_TXE));

    // DATA
    for(uint32_t j = 0; j < len; j++)
    {
        i2c[i]->DR = data[j];
        while (!(i2c[i]->SR1 & I2C_SR1_TXE));
    }

    // Esperar TXE (el buffer está vacío)
    while (!(i2c[i]->SR1 & I2C_SR1_TXE));
    // Esperar BTF (la transferencia real terminó en el bus)
    while (!(i2c[i]->SR1 & I2C_SR1_BTF));
    // Generar STOP
    i2c[i]->CR1 |= I2C_CR1_STOP;
}

/**
 * @brief Write multiple bytes directly to an I2C device (no register address).
 * @param device_address   7-bit I2C device address.
 * @param data             Pointer to the data bytes to be written.
 * @param len              Number of bytes to write.
 *
 * @details Sequence:
 *   - START condition
 *   - Send device address + write bit (0)
 *   - Send all data bytes directly
 *   - STOP condition
 *
 * @note Useful for devices that do not use internal registers (e.g., some sensors).
 */
void i2c_writeDevice(i2c_t i, uint8_t device_address, uint8_t *data, uint32_t len)
{
    if (i >= I2C_SIZE) return; // Validación
    
    i2c[i]->CR1 |= I2C_CR1_START;                     // Generate START
    while (!(i2c[i]->SR1 & I2C_SR1_SB));              // Wait for START sent

    i2c[i]->DR = (device_address << 1);               // Send address + write bit
    while (!(i2c[i]->SR1 & I2C_SR1_ADDR));            // Wait for address acknowledged

    // Clear ADDR flag
    (void)i2c[i]->SR1;
    (void)i2c[i]->SR2;

    for (uint32_t j = 0; j < len; j++)
    {
        i2c[i]->DR = data[j];                         // Send data byte
        while (!(i2c[i]->SR1 & I2C_SR1_TXE));         // Wait for TX buffer empty
    }

    i2c[i]->CR1 |= I2C_CR1_STOP;                      // Generate STOP
}

/**
 * @brief Read multiple bytes from a specific register of an I2C device.
 * @param device_address   7-bit I2C device address.
 * @param register_address Internal register address to read from.
 * @param data             Buffer to store the read data.
 * @param len              Number of bytes to read.
 *
 * @details Sequence:
 *   - START condition
 *   - Send device address + write bit (0)
 *   - Send register address
 *   - Repeated START
 *   - Send device address + read bit (1)
 *   - Enable ACK for all but the last byte
 *   - For each byte: wait for RXNE, read DR
 *   - For the last byte: disable ACK and generate STOP before reading
 *
 * @note The STOP is generated before reading the last byte, as required by STM32 I2C.
 */
void i2c_readRegDevice(i2c_t i, uint8_t device_address, uint8_t register_address, uint8_t *data, uint32_t len)
{
    
    if (i >= I2C_SIZE) return; // Validación    
    // WAIT BUSY
    while (i2c[i]->SR2 & I2C_SR2_BUSY);

    // START
    i2c[i]->CR1 |= I2C_CR1_START;

    while (!(i2c[i]->SR1 & I2C_SR1_SB));

    // WRITE ADDRESS
    i2c[i]->DR = (device_address << 1);

    while (!(i2c[i]->SR1 & I2C_SR1_ADDR));

    (void)i2c[i]->SR1;
    (void)i2c[i]->SR2;

    // REGISTER ADDRESS
    i2c[i]->DR = register_address;

    while (!(i2c[i]->SR1 & I2C_SR1_TXE));

    // REPEATED START
    i2c[i]->CR1 |= I2C_CR1_START;

    while (!(i2c[i]->SR1 & I2C_SR1_SB));

    // READ ADDRESS
    i2c[i]->DR = (device_address << 1) | 1;

    while (!(i2c[i]->SR1 & I2C_SR1_ADDR));

    // ENABLE ACK
    i2c[i]->CR1 |= I2C_CR1_ACK;

    (void)i2c[i]->SR1;
    (void)i2c[i]->SR2;

    for(uint32_t j = 0; j < len; j++)
    {
        // LAST BYTE
        if(j == (len - 1))
        {
            i2c[i]->CR1 &= ~I2C_CR1_ACK;
            i2c[i]->CR1 |= I2C_CR1_STOP;
        }

        while (!(i2c[i]->SR1 & I2C_SR1_RXNE));

        data[j] = i2c[i]->DR;
    }
}
/**
 * @brief Read multiple bytes directly from an I2C device (no register address).
 * @param device_address   7-bit I2C device address.
 * @param data             Buffer to store the read data.
 * @param len              Number of bytes to read.
 *
 * @details Sequence:
 *   - START condition
 *   - Send device address + write bit (0) – this is a dummy write to set the device?
 *   - Repeated START
 *   - Send device address + read bit (1)
 *   - Enable ACK for all but last byte
 *   - Read bytes, with STOP generated before the last read.
 *
 * @note Some devices require a dummy write before reading (e.g., to set pointer).
 *       For pure read without any register, you can skip the first write phase.
 *       This implementation keeps it for compatibility with devices that need it.
 */
void i2c_readDevice(i2c_t i, uint8_t device_address, uint8_t *data, uint32_t len)
{
    if (i >= I2C_SIZE) return; // Validación
    // Dummy write phase (some devices need this to set read mode)
    i2c[i]->CR1 |= I2C_CR1_START;
    while (!(i2c[i]->SR1 & I2C_SR1_SB));

    i2c[i]->DR = (device_address << 1);               // Write address
    while (!(i2c[i]->SR1 & I2C_SR1_ADDR));
    (void)i2c[i]->SR1;
    (void)i2c[i]->SR2;

    // Repeated start and read
    i2c[i]->CR1 |= I2C_CR1_START;                     // Repeated START
    while (!(i2c[i]->SR1 & I2C_SR1_SB));

    i2c[i]->DR = (device_address << 1) | 1;           // Read address
    while (!(i2c[i]->SR1 & I2C_SR1_ADDR));
    (void)i2c[i]->SR1;
    (void)i2c[i]->SR2;

    i2c[i]->CR1 |= I2C_CR1_ACK;                       // Enable ACK

    for (uint32_t j = 0; j < len; j++)
    {
        if (j == len - 1)                           // Last byte
        {
            i2c[i]->CR1 &= ~I2C_CR1_ACK;              // NACK
            i2c[i]->CR1 |= I2C_CR1_STOP;              // STOP before reading
        }
        while (!(i2c[i]->SR1 & I2C_SR1_RXNE));
        data[j] = i2c[i]->DR;
    }
}

/**
 * @brief Configures a GPIO pin as open-drain or push-pull (I2C helper).
 *
 * This function sets or clears the corresponding bit in the OTYPER
 * register of the selected GPIO port. I2C requires open-drain pins.
 *
 * @param p GPIO port identifier
 * @param pin Pin number (0 to 15)
 * @param en 1 = open-drain, 0 = push-pull
 * @return No return value
 */
void i2c_setOpenDrain(port_t p, uint8_t pin, uint8_t en)
{
    // If not within the range of the Micro's GPIOs, exit
    if (p < 0 || p > 6)
    {
        return;
    }

    // If the pin exceeds the number of pins in GPIOx
    if (pin > 15)
    {
        return;
    }

    if (en)
    {
        // Set the pin as open-drain
        gpio[p]->OTYPER |= (1U << pin);
    }
    else
    {
        // Set the pin as push-pull
        gpio[p]->OTYPER &= ~(1U << pin);
    }
}

/**
 * @brief Configures the output speed of a GPIO pin (I2C helper).
 *
 * This function sets the corresponding two bits in the OSPEEDR register
 * of the selected GPIO port.
 *
 * @param p GPIO port identifier
 * @param pin Pin number (0 to 15)
 * @param speed Speed value (0 = low, 1 = medium, 2 = high, 3 = very high)
 * @return No return value
 */
void i2c_setSpeed(port_t p, uint8_t pin, uint8_t speed)
{
    // If not within the range of the Micro's GPIOs, exit
    if (p < 0 || p > 6)
    {
        return;
    }

    // If the pin exceeds the number of pins in GPIOx
    if (pin > 15)
    {
        return;
    }

    // If speed exceeds the number of options in OSPEEDR
    if (speed > 3)
    {
        return;
    }

    // First clear what is in the GPIOx OSPEEDR for this pin
    gpio[p]->OSPEEDR &= ~(3U << (pin * 2));

    // Assign the entered speed to the entered pin
    // Pin is multiplied by two because each pin uses two bits in OSPEEDR
    gpio[p]->OSPEEDR |= ((uint32_t)speed << (pin * 2));
}