/**
 * @file main.c
 * @brief Test for the audio output path (I2S + CS43L22 + DMA).
 *
 * This code generates a 440 Hz sine wave in a buffer and sends it to the
 * CS43L22 codec via I2S and DMA. If the hardware is configured correctly,
 * you will hear a continuous tone through the headphone jack.
 */

#include <stdint.h>
#include <math.h>
#include "stm32f4xx.h"
#include "GPIO.h"
#include "I2C.h"
#include "CS43L22.h"
#include "I2S.h"
#include "DMA.h"

// --- Audio parameters ---
#define SAMPLE_RATE     48000       // 48 kHz sampling rate
#define SINE_FREQ       440         // 440 Hz (A4 note)
#define BUFFER_SIZE     1024        // Number of samples in the buffer
#define PI              3.14159265359f

// --- Audio buffer (16-bit samples) ---
uint16_t audio_buffer[BUFFER_SIZE];

/**
 * @brief Fills the audio buffer with a sine wave.
 */
void generate_sine_wave(void)
{
    for (int i = 0; i < BUFFER_SIZE; i++)
    {
        // Generate a sine wave and scale it to the DAC range (0-4095)
        // The DAC is 12-bit, but it's left-aligned in a 16-bit register,
        // so we shift left by 4 bits. (0-65535 range)
        float angle = 2.0f * PI * SINE_FREQ * i / SAMPLE_RATE;
        float sample = sinf(angle);
        
        // Convert to unsigned 16-bit (0 to 65535)
        // Add 1.0 to center it, then multiply by half the max value
        audio_buffer[i] = (uint16_t)((sample + 1.0f) * 32767.0f);
    }
}

int main(void)
{
    // 1. Initialize the system clock (assume 168 MHz, HSE = 8 MHz)
    // Note: You should have a function like system_clock_init() in your project.
    // For now, we assume SystemCoreClock is correctly set up.
    // system_clock_init(); 

    // 2. Initialize the I2C for the codec
    i2c_init(i2c1);
    
    // 3. Initialize the CS43L22 codec (Wake up and configure)
    cs43l22_init(i2c1);
    
    // 4. Initialize the I2S (PLLI2S + SPI3)
    i2s_pll_init();
    i2s_init();
    
    // 5. Fill the buffer with the sine wave
    generate_sine_wave();
    
    // 6. Configure the DMA for the I2S
    i2s_configDMA(audio_buffer, BUFFER_SIZE);
    
    // 7. Start the audio transmission!
    i2s_startDMA();
    
    // 8. Infinite loop (the DMA runs in the background)
    while (1)
    {
        // Do nothing, just let the DMA and I2S play the sine wave.
    }
}

void _init(void) { }
void _fini(void) { }




