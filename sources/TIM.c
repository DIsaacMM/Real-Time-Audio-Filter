/**
 * @file TIM.c
 * @brief Module that generates delays using hardware timers.
 *
 * This module provides functions to configure and use STM32 timers
 * for delays, frequency generation, and compare modes.
 *
 *
 */

#include "TIM.h" // Header file with timer definitions and macros


/**
 * @brief Initializes the timer pointer array
 * 
 * This function maps logical timer indices to actual hardware timer instances.
 * 
 * @return No return value
 */

TIM_TypeDef* TIM[TIM_SIZE] = {TIM2, TIM3, TIM4, TIM5, TIM9, TIM10, TIM11, TIM12, TIM13, TIM14}; 


/**
 * @brief Enables the clock for a specific timer
 * 
 * This function activates the RCC clock corresponding to the selected timer.
 * It also initializes the timer pointer array.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_initTimer(general_purpose_tim_t t)
{
    if (t >= TIM_SIZE) return;                       // Validate timer index range   
    
    if(t <= TIM_5)                                   // TIM2–TIM5 - APB1ENR bits 0–3
    {
        /*
            TIM2 = 0
            TIM3 = 1
            TIM4 = 2
            TIM5 = 3
        */
        RCC -> APB1ENR |= (1U << t);
        (void)RCC->APB1ENR;                          // Delay for the CLK to stabilize

    }
    else if (t <= TIM_11)                            // TIM9–TIM11 - APB2ENR bits 16–18
    {
        /*
            TIM9  = 4 + 12 = 16
            TIM10 = 5 + 12 = 17
            TIM11 = 6 + 12 = 18
        */

        RCC -> APB2ENR |= (1U << (t + 12)); 
        (void)RCC->APB2ENR;                          // Delay for the CLK to stabilize

    }

    else                                            // TIM12–TIM14 - APB1ENR bits 6–8
    {
        /*
            TIM12 = 7 - 1 = 6
            TIM13 = 8 - 1 = 7
            TIM14 = 9 - 1 = 8
        */
        RCC -> APB1ENR |= (1U << (t-1));
        (void)RCC->APB1ENR;                          // Delay for the CLK to stabilize
    }   

}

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

void tim_setTimerMs(general_purpose_tim_t t, uint32_t time_ms)
{

    if (t >= TIM_SIZE || time_ms < 1) return;                                          // Validate timer index range

    uint32_t counter_limit = 0; 
  
    if(t == TIM_2 || t == TIM_5)
    {
        /*
            If the TIM selected is TIM2 or TIM5  
            Than the counter is able to count to 
            4294967295 since it is a 32 bit counter
        */        
        counter_limit = 4294967295;                            
    }
    else
    {
        /*
            Every other TIMx only has a count limit
            of 65535 since they are 16 bit counters
        */        
        counter_limit = 65535;
    }
    
    TIM[t]->CR1 &= ~(1U << 0);                                          // Disable timer Counter (EN = 0, Clear bit 0)
    
    /*
    * PSC = (84 MHz / 1000) - 1 = 83,999
    * Each counter step lasts 1 ms:
    *   step_time = (PSC + 1) / TIMER_CLOCK_HZ = 84,000 / 84,000,000 = 1 ms
    */
    uint32_t psc = (TIMER_CLOCK_HZ / 1000U) - 1U;                       // Prescaler Value

    /*
        Auto Reload value According to the miliseconds specified
    */
    uint32_t arr = time_ms - 1U;                                        // Auto-reload value
    

    if (arr > counter_limit)                                                    // Limit ARR to the bit range
    {
        arr = counter_limit;
    } 
    if (arr < 1) 
    {
        arr = 1;
    }

    
    TIM[t]->PSC = psc;                                                  // Load prescaler value
    TIM[t]->ARR = arr;                                                  // Load auto-reload value
    TIM[t]->EGR |= (1U << 0);                                           // Generate update event (reload registers)
    TIM[t]->SR &= ~(1U << 0);                                           // Clear update flag
}

/**
 * @brief Configures a timer to generate a specific frequency
 * 
 * This function sets the timer to operate at a desired frequency
 * by adjusting prescaler and auto-reload values.
 * 
 * The prescaler sets how many clock cycles make up one "tick" of the counter.
 * 
 * The auto-reload register sets the maximum value the counter 
 * reaches before it resets to zero and generates an update event. 
 * 
 * f_event = timer_clock / ((PSC + 1) × (ARR + 1))
 * 
 * @param t Timer index
 * @param freq_hz Desired frequency in Hz
 * @return No return value
 */
void tim_setTimerFreq(general_purpose_tim_t t, uint32_t freq_hz)
{
    if (t >= TIM_SIZE || freq_hz < 1) return;   // Validate timer index range
        
    uint32_t counter_limit = 0; 

    if(t == TIM_2 || t == TIM_5)
    {
        /*
            If the TIM selected is TIM2 or TIM5  
            Than the counter is able to count to 
            4294967295 since it is a 32 bit counter
        */        
        counter_limit = 4294967295;                            
    }
    else
    {
        /*
            Every other TIMx only has a count limit
            of 65535 since they are 16 bit counters
        */        
        counter_limit = 65535;
    }

    TIM[t]->CR1 &= ~(1U << 0);                                              // Disable timer

    // Minimum prescaler so that ARR fits in the counter limit
    uint32_t total = TIMER_CLOCK_HZ / freq_hz;
    uint32_t psc = total / (counter_limit + 1U);
    if (psc > 65535U) psc = 65535U;

    uint32_t arr = (TIMER_CLOCK_HZ / ((psc + 1U) * freq_hz)) - 1U;
    
    if (arr > counter_limit) return;                                       // frequency too low for this timer

    TIM[t]->PSC = psc;                                                     // Set prescaler
    TIM[t]->ARR = arr;                                                     // Set auto-reload
    TIM[t]->EGR |= (1U << 0);                                              // Apply configuration
    TIM[t]->SR &= ~(1U << 0);                                              // Clear flag
}

/**
 * @brief Enables the timer
 * 
 * This function starts the timer counting.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_enableTimer(general_purpose_tim_t t)
{
    if (t >= TIM_SIZE) return;                                          // Validate timer index range
    TIM[t]->CR1 |= (1U << 0);  // Set CEN bit (enable counter)
}

/**
 * @brief Disables the timer
 * 
 * This function stops the timer counting.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_disableTimer(general_purpose_tim_t t)
{
    if (t >= TIM_SIZE) return;                                          // Validate timer index range

    TIM[t]->CR1 &= ~(1U << 0);  // Clear CEN bit (disable counter)
}

/**
 * @brief Waits for the timer to overflow (blocking)
 * 
 * This function continuously polls the update flag until
 * the timer completes its cycle.
 * 
 * @param t Timer index
 * @return No return value
 */

void tim_waitTimer(general_purpose_tim_t t)
{
    if (t >= TIM_SIZE) return;                                          // Validate timer index range

    while (!(TIM[t]->SR & (1<<0)))  // Wait for update flag (UIF)
    {
        __NOP();                    // Idle instruction (no operation)
    }
    TIM[t]->SR &= ~(1U << 0);       // Clear update flag
}

/**
 * @brief Sets the compare value for a timer channel
 *
 * The hardware constantly compares the counter (CNT) with the value
 * written into CCRx. When CNT == CCRx, an event is generated.
 *
 * This function only writes the CCRx register. The channel mode and
 * output enable must be configured separately with
 * tim_setTimerCompareMode() and tim_enableTimerCompareChannel().
 *
 * @param t             Timer index
 * @param channel       Channel number (1 to 4)
 * @param compare_value Value to compare (relative to ARR)
 * @return No return value
 */

    void tim_setTimerCompareChannelValue(general_purpose_tim_t t, uint8_t channel, uint16_t compare_value)
    {
        if (t >= TIM_SIZE) return;                                          // Validate timer index range

        // Determine how many channels this timer actually has
        uint8_t max_channels;
        if (t <= TIM_5) max_channels = 4;   // TIM2–TIM5
        else if (t == TIM_9 || t == TIM_12) max_channels = 2;
        else max_channels = 1;   // TIM10,11,13,14

        if (channel < 1 || channel > max_channels) return;

        // Disable the channel output before reconfiguring
        TIM[t]->CCER &= ~(1U << (channel * 4 - 4));

        switch (channel)
        {
        case 1:
            TIM[t]->CCR1 = compare_value; 
            break;
        case 2:
            TIM[t]->CCR2 = compare_value; 
            break;
        case 3:
            TIM[t]->CCR3 = compare_value; 
            break;
        case 4:
            TIM[t]->CCR4 = compare_value; 
            break;
        }
    }

/**
 * @brief Configures the compare mode of a timer channel
 *
 * This function sets the output compare mode using CCMR registers.
 *
 * Modes (OCxM bits):
 * - 000 (0) = Frozen: the output stays as is, no action on match
 * - 001 (1) = Active: the output is set to active level on match
 * - 010 (2) = Inactive: the output is set to inactive level on match
 * - 011 (3) = Toggle: the output toggles on match
 * - 100 (4) = Force inactive: the output is forced to inactive level
 * - 101 (5) = Force active: the output is forced to active level
 * - 110 (6) = PWM mode 1: output is active while CNT < CCR
 * - 111 (7) = PWM mode 2: output is inactive while CNT < CCR
 * 
 * Channels 1 and 2 are modified by the CCMR1 while Channels 3 and 4 
 * by CCMR2. 
 * 
 * 
 *
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @param mode Compare mode (0-7)
 * @return No return value
 */

void tim_setTimerCompareMode(general_purpose_tim_t t, uint8_t channel, uint8_t mode)
{
    if (t >= TIM_SIZE) return;
    if (mode > 7U) return;

    // Determine how many channels this timer actually has
    uint8_t max_channels;
    if (t <= TIM_5) max_channels = 4;   // TIM2–TIM5
    else if (t == TIM_9 || t == TIM_12) max_channels = 2;
    else max_channels = 1;   // TIM10,11,13,14

    if (channel < 1 || channel > max_channels) return;

    if(channel == 1 || channel == 2)
    {
         
        uint32_t shift = (channel - 1) * 8;

        TIM[t]->CCMR1 &= ~(7 << (shift + 4));   // Clear mode bits ~7 = 000
        
        TIM[t]->CCMR1 |= (mode << (shift + 4)); // Set mode

        TIM[t]->CCMR1 |= (1U << (shift + 3));   // OCxPE = 1
        
        TIM[t]->CCMR1 &= ~(3 << shift);         // Configure as output
    }
    else if(channel == 3 || channel == 4)
    {
        uint8_t shift = (channel - 3) * 8;

        TIM[t]->CCMR2 &= ~(7 << (shift + 4));   // Clear mode bits
        
        TIM[t]->CCMR2 |= (mode << (shift + 4)); // Set mode

        TIM[t]->CCMR2 |= (1U << (shift + 3));   // OCxPE = 1
        
        TIM[t]->CCMR2 &= ~(3 << shift);         // Configure as output
    }
}

/**
 * @brief Enables a timer compare channel
 * 
 * This function activates the output of a specific channel.
 * 
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @return No return value
 */

void tim_enableTimerCompareChannel(general_purpose_tim_t t, uint8_t channel)
{
    if (t >= TIM_SIZE) return;

    // Determine how many channels this timer actually has
    uint8_t max_channels;
    if (t <= TIM_5) max_channels = 4;   // TIM2–TIM5
    else if (t == TIM_9 || t == TIM_12) max_channels = 2;
    else max_channels = 1;   // TIM10,11,13,14

    if (channel < 1 || channel > max_channels) return; 


    uint8_t shift = (channel - 1) * 4;

    TIM[t]->CCER |= (1 << shift);   // Enable channel output

}

/**
 * @brief Disables a timer compare channel
 * 
 * This function deactivates the output of a specific channel.
 * 
 * @param t Timer index
 * @param channel Channel number (1 to 4)
 * @return No return value
 */

void tim_disableTimerCompareChannel(general_purpose_tim_t t, uint8_t channel)
{
    if (t >= TIM_SIZE) return;

    // Determine how many channels this timer actually has
    uint8_t max_channels;
    if (t <= TIM_5) max_channels = 4;   // TIM2–TIM5
    else if (t == TIM_9 || t == TIM_12) max_channels = 2;
    else max_channels = 1;   // TIM10,11,13,14
    if (channel < 1 || channel > max_channels) return; 


    uint8_t shift = (channel - 1) * 4;

    TIM[t]->CCER &= ~(1 << shift); // Disable channel output

}