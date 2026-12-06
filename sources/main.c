/**
 * @file main.c
 * @brief Test for the audio output path (I2S + CS43L22 + DMA).
 *
 * This code generates a 440 Hz tone using a precomputed sine table.
 * LED indicators are used to debug the initialization sequence.
 */

#include <stdint.h>
#include "stm32f4xx.h"
#include "GPIO.h"
#include "I2C.h"
#include "CS43L22.h"
#include "I2S.h"
#include "DMA.h"
#include "Jack.h"
#include "Timer.h"

/* --- Audio parameters --- */
#define SAMPLE_RATE     48000
#define SINE_FREQ       440
#define BUFFER_SIZE     1024
#define SINE_TABLE_SIZE 64

/* --- Audio buffer --- */
uint16_t audio_buffer[BUFFER_SIZE];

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

void init_LEDS(void)
{
    gpio_setPinMode(D, 12, 1); // Verde
    gpio_setPinMode(D, 13, 1); // Naranja
    gpio_setPinMode(D, 14, 1); // Rojo
    gpio_setPinMode(D, 15, 1); // Azul

    gpio_clearPin(D, 12);
    gpio_clearPin(D, 13);
    gpio_clearPin(D, 14);
    gpio_clearPin(D, 15);
}

int main(void)
{
    /* =======================================================
     * 1. GPIO + LEDs
     * ======================================================= */
    gpio_initPort(D);
    init_LEDS();

    /* Naranja ON: main started */
    gpio_setPin(D, 13);

    /* =======================================================
     * 2. I2C GPIO pins + I2C peripheral
     * ======================================================= */
    jack_i2c_gpio_init();   /* PB6/PB9 AF4 + open-drain + speed */
    i2c_init(i2c1);

    /* Verde ON: I2C initialized */
    gpio_setPin(D, 12);
    gpio_clearPin(D, 13);   /* Naranja OFF */

    /* =======================================================
     * 3. Timer init (needed by cs43l22_init for delays)
     * ======================================================= */
    timer_init(TIM_2);

    /* =======================================================
     * 4. CS43L22 init (includes HW reset + magic sequence)
     * ======================================================= */
    cs43l22_init(i2c1);

    /* Rojo ON: codec responded */
    gpio_setPin(D, 14);
    gpio_clearPin(D, 12);   /* Verde OFF */

    /* =======================================================
     * 5. Apply Jack defaults (headphones + volume + unmute)
     * ======================================================= */
    jack_selectHeadphones();
    jack_setVolume(224);
    jack_unmute();

    /* =======================================================
     * 6. I2S + DMA
     * ======================================================= */
    i2s_pll_init();
    i2s_init();
    generate_sine_wave();
    i2s_configDMA(audio_buffer, BUFFER_SIZE);
    i2s_startDMA();

    /* Azul ON: everything ready, transmitting */
    gpio_setPin(D, 15);
    gpio_clearPin(D, 14);   /* Rojo OFF */

    /* =======================================================
     * 7. Main loop
     * ======================================================= */
    while (1)
    {
        gpio_togglePin(D, 15);
        for (volatile uint32_t i = 0; i < 100000; i++) { __NOP(); }
    }
}

void _init(void) { }
void _fini(void) { }