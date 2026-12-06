/**
 * @file main.c
 * @brief Test for the audio output path (I2S + CS43L22 + DMA).
 *
 * This code generates a 440 Hz tone using a precomputed sine table.
 * It includes LED indicators and PD4 reset handling to debug the I2C initialization.
 */

#include <stdint.h>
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
#define SINE_TABLE_SIZE 64          // Number of points in our sine table

// --- Audio buffer (16-bit samples) ---
uint16_t audio_buffer[BUFFER_SIZE];

// Tabla precalculada de 1 ciclo de una onda senoidal (escala 0-65535)
const uint16_t sine_table[SINE_TABLE_SIZE] = {
    32768, 35990, 39160, 42248, 45225, 48064, 50740, 53228,
    55506, 57553, 59351, 60884, 62139, 63106, 63777, 64148,
    64217, 63986, 63460, 62645, 61552, 60194, 58586, 56746,
    54694, 52452, 50044, 47495, 44832, 42080, 39268, 36423,
    33573, 30747, 27973, 25278, 22690, 20233, 17934, 15815,
    13897, 12198, 10733, 9514,  8550,  7846,  7404,  7218,
    7288,  7610,  8178,  8986,  10025, 11285, 12754, 14419,
    16265, 18275, 20432, 22717, 25111, 27595, 30148, 32750
};

/**
 * @brief Fills the audio buffer with a sine wave using a look-up table.
 */
void generate_sine_wave(void)
{
    uint32_t phase_accumulator = 0;
    uint32_t phase_step = (SINE_FREQ * SINE_TABLE_SIZE * 65536) / SAMPLE_RATE;

    for (int i = 0; i < BUFFER_SIZE; i++)
    {
        uint32_t index = (phase_accumulator >> 16) % SINE_TABLE_SIZE;
        audio_buffer[i] = sine_table[index];
        phase_accumulator += phase_step;
    }
}

// Pequeño retardo para estabilización del hardware
void delay_ms(volatile uint32_t ms)
{
    for (volatile uint32_t i = 0; i < ms * 8000; i++) 
    {
        __NOP();
    }
}

int main(void)
{
    // =======================================================
    // 1. Configurar LEDs y Pines de Control
    // =======================================================
    gpio_initPort(D); 
    gpio_setPinMode(D, 12, 1); // Verde
    gpio_setPinMode(D, 13, 1); // Naranja
    gpio_setPinMode(D, 14, 1); // Rojo
    gpio_setPinMode(D, 15, 1); // Azul
    gpio_setPinMode(D, 4, 1);  // PD4 - Reset del CS43L22

    // Apagar todos los LEDs al inicio
    gpio_clearPin(D, 12);
    gpio_clearPin(D, 13);
    gpio_clearPin(D, 14);
    gpio_clearPin(D, 15);

    // --- PRUEBA 1: LED Naranja ---
    gpio_setPin(D, 13); // Naranja ON

    // =======================================================
    // 2. Configurar I2C (Pines PB6 y PB9)
    // =======================================================
    gpio_initPort(B);
    gpio_setAlternateFunction(B, 6, 4); // PB6 SCL -> AF4
    gpio_setAlternateFunction(B, 9, 4); // PB9 SDA -> AF4

    // MUY IMPORTANTE: El I2C requiere Open-Drain en los pines.
    // Usamos el registro directamente para no modificar tu driver GPIO.
    GPIOB->OTYPER |= (1 << 6) | (1 << 9); 

    // =======================================================
    // 3. Inicializar I2C y Despertar el Códec
    // =======================================================
    i2c_init(i2c1);
    gpio_setPin(D, 12);   // Verde ON (I2C inicializado)
    gpio_clearPin(D, 13); // Naranja OFF

    // ¡DESPERTAR EL CÓDEC! (Poner PD4 en alto)
    gpio_setPin(D, 4);    
    delay_ms(50);         // Esperar 50 ms a que el chip se estabilice

    // Inicializar Códec por I2C
    cs43l22_init(i2c1);
    gpio_setPin(D, 14);   // Rojo ON (Códec respondió)
    gpio_clearPin(D, 12); // Verde OFF

    // =======================================================
    // 4. Inicializar Audio y Arrancar
    // =======================================================
    i2s_pll_init();
    i2s_init();
    generate_sine_wave();
    i2s_configDMA(audio_buffer, BUFFER_SIZE);
    i2s_startDMA();

    gpio_setPin(D, 15);   // Azul ON (Todo listo, transmitiendo)
    gpio_clearPin(D, 14); // Rojo OFF

    // =======================================================
    // 5. Bucle Infinito
    // =======================================================
    while (1)
    {
        // Parpadeo muy rápido para indicar que el procesador está vivo
        gpio_togglePin(D, 15);
        for(volatile uint32_t i = 0; i < 100000; i++) { __NOP(); }
    }
}



void _init(void) { }
void _fini(void) { }