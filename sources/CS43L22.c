// CS43L22.c
#include "CS43L22.h"

// Función auxiliar para escribir un solo registro (escribe 1 byte de dato)
void cs43l22_writeReg(i2c_t i2c_idx, uint8_t reg, uint8_t data)
{
    i2c_writeRegDevice(i2c_idx, CS43L22_ADDR, reg, &data, 1);
}

void cs43l22_init(i2c_t i2c_idx)
{
    // 1. (Hardware) Asegurar que el pin de RESET esté en HIGH
    gpio_setPinMode(D, 4, 1);  // PD4 - Reset del CS43L22

        /* 2. Hardware reset sequence */
    gpio_clearPin(D, 4);      /* RESET low */
    timer_delay_ms(TIM_2, 1);   /* stabilization time */               /* minimum 1 us per datasheet; 1 ms is safe */

    gpio_setPin(D, 4);      /* RESET high: wake up the codec */
    timer_delay_ms(TIM_2, 50);   /* stabilization time */              /* wait for the chip to stabilize */

    // 2. Secuencia Mágica de inicialización (del datasheet)
    cs43l22_writeReg(i2c_idx, 0x00, 0x99);
    cs43l22_writeReg(i2c_idx, 0x47, 0x80);
    cs43l22_writeReg(i2c_idx, 0x32, 0x80);
    cs43l22_writeReg(i2c_idx, 0x32, 0x00);
    cs43l22_writeReg(i2c_idx, 0x00, 0x00);

    // 3. Mantener el chip en bajo consumo mientras se configura
    cs43l22_writeReg(i2c_idx, 0x02, 0x01); // Power Control 1

    // 4. Configurar ruta de salida (Auriculares ON, Altavoces OFF)
    cs43l22_writeReg(i2c_idx, 0x04, 0xAF); // Power Control 2

    // 5. Configurar reloj (Auto-detección de MCLK)
    cs43l22_writeReg(i2c_idx, 0x05, 0x81); // Clocking Control (0x81 es común)

    // 6. Configurar formato de audio (I2S, 16 bits, modo esclavo)
    cs43l22_writeReg(i2c_idx, 0x06, 0x07); // Interface Control 1

    // 7. Ajustes opcionales (desactivar rampas suaves para evitar clics)
    cs43l22_writeReg(i2c_idx, 0x0A, 0x00); // Analog Zero Cross / Soft Ramp
    cs43l22_writeReg(i2c_idx, 0x0E, 0x04); // Misc Control (Digital Soft Ramp)

    // 8. ENCENDIDO FINAL (Power Up)
    cs43l22_writeReg(i2c_idx, 0x02, 0x9E); // Power Control 1 (Encendido total)
}