/**
 * @file    Jack.c
 * @brief   Self-contained driver for the audio jack output.
 * @details Configures the I2C GPIO pins (PB6/PB9), initializes the I2C
 *          peripheral and the CS43L22 codec, and exposes a simple API
 *          so the application only needs to call jack_*() functions.
 */

#include "Jack.h"
#include "I2C.h"
#include "CS43L22.h"
#include "GPIO.h"

/** @brief Default master volume (~-10 dB). Adjust to taste. */
#define JACK_DEFAULT_VOLUME   224   /* 0xE0 */

/** @brief I2C port used to communicate with the CS43L22. */
#define JACK_I2C_PORT         i2c1

/**
 * @brief   Configure the I2C GPIO pins (PB6 = SCL, PB9 = SDA).
 * @details Sets both pins to Alternate Function 4, open-drain, and
 *          very high speed, as required by the I2C peripheral.
 */
void jack_i2c_gpio_init(void)
{
    gpio_initPort(B);
    gpio_setAlternateFunction(B, 6, 4);  /* PB6 SCL -> AF4 */
    gpio_setAlternateFunction(B, 9, 4);  /* PB9 SDA -> AF4 */

    /* Open-drain and speed are set through the I2C driver helpers */
    i2c_setOpenDrain(B, 6, 1);
    i2c_setOpenDrain(B, 9, 1);
    i2c_setSpeed(B, 6, 3);
    i2c_setSpeed(B, 9, 3);
}

/**
 * @brief   Initialize the audio jack.
 * @details Configures the I2C GPIO pins, initializes the I2C peripheral,
 *          initializes the CS43L22 codec (including HW reset), and
 *          applies the default output and volume settings.
 */
void jack_init(void)
{
    /* 1. Configure I2C GPIO pins */
    jack_i2c_gpio_init();

    /* 2. Initialize I2C peripheral (no GPIO config here) */
    i2c_init(JACK_I2C_PORT);

    /* 3. Initialize the codec (HW reset + magic sequence) */
    cs43l22_init(JACK_I2C_PORT);

    /* 4. Apply default configuration */
    jack_selectHeadphones();
    jack_setVolume(JACK_DEFAULT_VOLUME);
    jack_unmute();
}

/**
 * @brief   Enable the audio jack output.
 * @details Powers up the codec and enables the headphone output.
 */
void jack_enable(void)
{
    /* Power Control 1: full power up (0x9E) */
    cs43l22_writeReg(JACK_I2C_PORT, 2, 158);

    /* Power Control 2: headphones ON (0xAF) */
    cs43l22_writeReg(JACK_I2C_PORT, 4, 175);
}

/**
 * @brief   Disable the audio jack output.
 * @details Turns off the headphone output and puts the codec in low power.
 */
void jack_disable(void)
{
    /* Power Control 2: headphones OFF */
    cs43l22_writeReg(JACK_I2C_PORT, 4, 0);

    /* Power Control 1: low power (0x01) */
    cs43l22_writeReg(JACK_I2C_PORT, 2, 1);
}

/**
 * @brief   Set the master volume.
 * @param   vol  Volume level (0 = mute, 255 = maximum).
 */
void jack_setVolume(uint8_t vol)
{
    /* Master volume left / right */
    cs43l22_writeReg(JACK_I2C_PORT, 32, vol);   /* 0x20 */
    cs43l22_writeReg(JACK_I2C_PORT, 33, vol);   /* 0x21 */
}

/**
 * @brief   Mute the audio output.
 */
void jack_mute(void)
{
    cs43l22_writeReg(JACK_I2C_PORT, 4, 0);
}

/**
 * @brief   Unmute the audio output.
 */
void jack_unmute(void)
{
    cs43l22_writeReg(JACK_I2C_PORT, 4, 175);   /* 0xAF */
}

/**
 * @brief   Select the headphone output.
 * @details Headphones ON, speakers OFF.
 */
void jack_selectHeadphones(void)
{
    cs43l22_writeReg(JACK_I2C_PORT, 4, 175);   /* 0xAF */
}

/**
 * @brief   Select the speaker output.
 * @details Headphones OFF, speakers ON (adjust value for your board).
 */
void jack_selectSpeakers(void)
{
    cs43l22_writeReg(JACK_I2C_PORT, 4, 250);   /* 0xFA */
}