/**
 * @file main.c
 * @brief 
 *
 * @authors 
 *
 */
#include <stdint.h>
#include "Mic.h"
#include "Timer.h"


// Microphone Global Constants
#define MICROPHONE_GPIO A
#define MICROPHONE_PIN 1

// ADC Global Constants
#define ADC_CHANNEL 1
#define ANALOG_MODE 3
#define ADC_MAX_VALUE 4095                                  // Maximum ADC value for 12-bit resolution
#define ADC_TO_PERCENT(adc) ((adc * 100) / ADC_MAX_VALUE)   // Global function for macro for conversion

// Conversion Mode Selection
#define SINGLE_CONVERSION_MODE 0                            // Use single mode for event-time control
#define CONTINUOUS_CONVERSION_MODE 1                        // Use continuous mode for real-time control

// Timer Global Constants
#define TIMx TIM_2                                          // Timer used for delay
#define DELAY_500_MS 500                                    // Delay 500ms

/**
 * @brief Main function - entry point of the program
 * 
 * This function initializes the ADC Microphone, timer, and serial interface.
 * It then continuously reads the potentiometer value and prints it
 * over UART with a 500ms delay.
 * 
 * @return int Always returns 0 (the infinite loop is never exited)
 */


int main()
{
    uint32_t adc_value = 0; // Raw ADC reading (0-4095)
    uint32_t voltage = 0; 

    // ADC Microphone
    mic_init(ADC_CHANNEL, MICROPHONE_GPIO, MICROPHONE_PIN, ANALOG_MODE); // Initialize sensor (ADC) on the specified channel
    mic_startConversion(ADC_CHANNEL, CONTINUOUS_CONVERSION_MODE); // Start continuous conversions for real-time control


    while (1)
    {
        
    }
    return 0; 
}

void _init(void) { }
void _fini(void) { }




