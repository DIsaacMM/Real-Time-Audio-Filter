#ifndef DMA_H  //If DMA_H is not defined
#define DMA_H  // define

/**
 * @file DMA.h
 * @brief Module that manipulates a GPIO for a STM23
 * 
 * The user may use this module with multiple functions to:
 * Initialize a STM32 GPIO port and manipulate a specific pin 
 * 
 * @author David Mijares
 */


#include <stdint.h>
#include "stm32f4xx.h"

typedef enum dma
 {
    DMA_1, 
    DMA_2,
    DMA_SIZE
 }dma_t; 


extern DMA_TypeDef* dma[DMA_SIZE]; 

/**
 * @brief Enables the clock for the selected DMA controller.
 *
 * @param d DMA index (DMA_1, DMA_2)
 * @return No return value
 */
void dma_init(dma_t d);


/**
 * @brief Configures a DMA stream with the given parameters.
 *
 * Prepares a stream of the selected DMA controller to perform a transfer
 * between a peripheral and memory. The stream is left disabled; it must be
 * enabled later with dma_start().
 *
 * @param d           DMA controller index (DMA_1, DMA_2)
 * @param stream_idx  Stream number (0-7)
 * @param channel     DMA channel (0-7). Fixed per peripheral in STM32F4.
 * @param periph_addr Peripheral data register address (PAR)
 * @param mem_addr    Memory buffer address (M0AR)
 * @param size        Number of transfers (NDTR)
 * @param direction   Transfer direction (0: Peripheral -> Memory, 1: Memory -> Peripheral, 2: Memory -> Memory)
 * @param circular    Circular mode (0: normal, 1: circular)
 * @param minc        Memory increment (0: disable, 1: enable)
 * @param pinc        Peripheral increment (0: disable, 1: enable)
 * @param psize       Peripheral data size (0: 8-bit, 1: 16-bit, 2: 32-bit)
 * @param msize       Memory data size (0: 8-bit, 1: 16-bit, 2: 32-bit)
 * @param priority    Priority level (0: low, 1: medium, 2: high, 3: very high)
 * @return No return value
 */
void dma_config_stream(dma_t d, uint8_t stream_idx, uint8_t channel, uint32_t periph_addr, uint32_t mem_addr, uint16_t size,
                       uint32_t direction, uint8_t circular, uint8_t minc, uint8_t pinc,
                       uint8_t psize, uint8_t msize, uint8_t priority);


/**
 * @brief Returns a pointer to the selected DMA stream.
 *
 * Uses a switch statement to map (controller, stream index) to the
 * corresponding DMA_Stream_TypeDef pointer. This avoids magic numbers
 * and makes the code more readable and portable.
 *
 * @param dma_idx    DMA controller index (DMA_1, DMA_2)
 * @param stream_idx Stream number (0-7)
 * @return Pointer to the DMA stream, or 0 if the index is invalid.
 */
DMA_Stream_TypeDef* dma_get_stream(dma_t dma_idx, uint8_t stream_idx); 


/**
 * @brief Enables a DMA stream to start the transfer.
 *
 * Sets the EN bit of the selected stream. The stream must have been
 * configured beforehand with dma_config_stream(). Note that this function
 * only enables the DMA stream; if the peripheral needs its own DMA request
 * bit (e.g. ADC_CR2_DMA), it must be enabled separately.
 *
 * @param d          DMA controller index (DMA_1, DMA_2)
 * @param stream_idx Stream number (0-7)
 * @return No return value
 */

void dma_start(dma_t d, uint8_t stream_idx);

/**
 * @brief Disables a DMA stream to stop the transfer.
 *
 * Clears the EN bit of the selected stream. The stream must have been
 * configured beforehand with dma_config_stream(). Note that this function
 * only stops the DMA stream; if the peripheral has its own DMA request
 * bit enabled (e.g. ADC_CR2_DMA), it must be disabled separately.
 *
 * @param d          DMA controller index (DMA_1, DMA_2)
 * @param stream_idx Stream number (0-7)
 * @return No return value
 */

void dma_stop(dma_t d, uint8_t stream_idx);

/**
 * @brief Enables HT and TC interrupts for a DMA stream.
 *
 * Sets the Half-Transfer (HTIE) and Transfer-Complete (TCIE) bits
 * in the stream's Control Register (CR), and enables the
 * corresponding IRQ line in the NVIC so the CPU can receive
 * the interrupt requests.
 *
 * The IRQ number is derived from the DMA controller and stream
 * index, taking advantage of the consecutive numbering of the
 * DMA IRQ lines in the STM32F4 family.
 *
 * @param d          DMA controller index (DMA_1, DMA_2)
 * @param stream_idx Stream number (0-7)
 * @return No return value
 *
 * @note The user must implement the corresponding IRQ handler
 *       (e.g. DMA2_Stream0_IRQHandler) to react to the
 *       interrupts once they are enabled.
 * @note Both bits are enabled at once. If only one is needed,
 *       the caller should manipulate the CR register directly.
 */
void dma_enableInterrupts(dma_t d, uint8_t stream_idx);

//DMA_Stream_TypeDef

#endif