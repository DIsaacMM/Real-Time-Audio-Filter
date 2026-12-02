#ifndef TIM_H  //If TIM_H is not defined
#define TIM_H  // define
/**
 * @file TIM.h
 * @brief Module that generates delays using hardware timers.
 *
 * This module provides functions to configure and use STM32 timers
 * for delays, frequency generation, and compare modes.
 *
 *
 */


#include <stdint.h>
#include "stm32f4xx.h" 

#define TIMER_CLOCK_HZ 84000000 // 84 MHz

typedef enum general_purpose_tim
{
    TIM_2 = 0,
    TIM_3 = 1,
    TIM_4 = 2,
    TIM_5 = 3,

    TIM_9 = 4,
    TIM_10 = 5,
    TIM_11 = 6,
    TIM_12 = 7,
    TIM_13 = 8,
    TIM_14 = 9,
    
    TIM_SIZE = 10  
} general_purpose_tim_t;

extern TIM_TypeDef* TIM[TIM_SIZE];


/**
 * @brief Enables the clock for a specific timer
 * 
 * This function activates the RCC clock corresponding to the selected timer.
 * It also initializes the timer pointer array.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_initTimer(general_purpose_tim_t t);

/**
 * @brief Configures a timer to generate a delay in milliseconds
 * 
 * This function sets the prescaler and auto-reload values to produce
 * a delay based on the specified time in milliseconds.
 * 
 * The prescaler sets how many clock cycles make up one "tick" of the counter.
 * 
 * The auto-reload register sets the maximum value the counter 
 * reaches before it resets to zero and generates an update event. 
 * 
 * f_event = timer_clock / ((PSC + 1) × (ARR + 1))
 * 
 * @param t Timer index
 * @param time_ms Time in milliseconds
 * @return No return value
 */

void tim_setTimerMs(general_purpose_tim_t t, uint32_t time_ms);

/**
 * @brief Configures a timer to generate a specific frequency
 * 
 * This function sets the timer to operate at a desired frequency
 * by adjusting prescaler and auto-reload values.
 * 
 * @param t Timer index
 * @param freq_hz Desired frequency in Hz
 * @return No return value
 */
void tim_setTimerFreq(general_purpose_tim_t t, uint32_t freq_hz);

/**
 * @brief Enables the timer
 * 
 * This function starts the timer counting.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_enableTimer(general_purpose_tim_t t);

/**
 * @brief Disables the timer
 * 
 * This function stops the timer counting.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_disableTimer(general_purpose_tim_t t);

/**
 * @brief Waits for the timer to overflow (blocking)
 * 
 * This function continuously polls the update flag until
 * the timer completes its cycle.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_waitTimer(general_purpose_tim_t t);

/**
 * @brief Sets the compare value for a timer channel
 * 
 * This function writes a value into the corresponding CCR register.
 * 
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @param compare_value Value to compare
 * @return No return value
 */

void tim_setTimerCompareChannelValue(general_purpose_tim_t t, uint8_t channel, uint16_t compare_value);
/**
 * @brief Configures the compare mode of a timer channel
 * 
 * This function sets the output compare mode using CCMR registers.
 * 
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @param mode Compare mode (0–7)
 * @return No return value
 */

void tim_setTimerCompareMode(general_purpose_tim_t t, uint8_t channel, uint8_t mode);
/**
 * @brief Enables a timer compare channel
 * 
 * This function activates the output of a specific channel.
 * 
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @return No return value
 */

void tim_enableTimerCompareChannel(general_purpose_tim_t t, uint8_t channel);

/**
 * @brief Disables a timer compare channel
 * 
 * This function deactivates the output of a specific channel.
 * 
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @return No return value
 */

void tim_disableTimerCompareChannel(general_purpose_tim_t t, uint8_t channel);

#endif