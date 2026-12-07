/**
 * @file DMA.c
 * @brief 
 * 
 *
 * @authors David Mijares
 *
 */
#include "DMA.h"

DMA_TypeDef* dma[DMA_SIZE] = {DMA1, DMA2}; 


/**
 * @brief Enables the clock for the selected DMA controller.
 *
 * @param d DMA index (DMA_1, DMA_2)
 * @return No return value
 */
void dma_init(dma_t d)
{
    if(d >= DMA_SIZE) return; 

    switch (d)
    {
    case DMA_1: // Case for DMA1
        RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
        break;
    case DMA_2: // Case for DMA2
        RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
        break; 
    default:
        break;
    }
}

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
void dma_config_stream(dma_t d, uint8_t stream_idx, uint8_t channel, uint32_t periph_addr, uint32_t mem_addr, uint16_t size, uint32_t direction, uint8_t circular, uint8_t minc, uint8_t pinc, uint8_t psize, uint8_t msize, uint8_t priority)
{

    if (d >= DMA_SIZE || stream_idx > 7 || channel > 7) return;     // Validate the DMA controller, stream and channel indices.

    DMA_Stream_TypeDef *stream = dma_get_stream(d, stream_idx);     // Get the pointer to the selected stream.
    if (stream == 0) return;                                        // Validate ff the stream pointer is valid 

    stream->CR &= ~DMA_SxCR_EN;                                     // Disable the stream before writing to its configuration registers.
    while (stream->CR & DMA_SxCR_EN);                               // Wait until the stream is fully disabled.


    // Set the peripheral address (source or destination, depending on DIR).
    stream->PAR = periph_addr;   // DMA stream x peripheral address register
    // Set the memory address (the other side of the transfer).
    stream->M0AR = mem_addr;     // DMA stream x memory 0 address register
    // Set the number of transfers to perform.
    stream->NDTR = size;         // DMA stream x number of data register


    stream->CR = 0;   // Clear the whole CR register

    
    stream->CR |= (channel << DMA_SxCR_CHSEL_Pos);                  // Set the DMA channel (CHSEL field, bits 27-25).

    // Set the transfer direction (DIR field, bits 7-6).
    // 0: peripheral to memory, 1: memory to peripheral, 2: memory to memory.
    stream->CR |= (direction << DMA_SxCR_DIR_Pos);

    // Set the stream priority (PL field, bits 17-16).
    // 0: low, 1: medium, 2: high, 3: very high.
    stream->CR |= (priority << DMA_SxCR_PL_Pos);

    // Set the peripheral data size (PSIZE field, bits 12-11).
    // 0: 8-bit, 1: 16-bit, 2: 32-bit.
    stream->CR |= (psize << DMA_SxCR_PSIZE_Pos);

    // Set the memory data size (MSIZE field, bits 14-13).
    // 0: 8-bit, 1: 16-bit, 2: 32-bit. Must match PSIZE for clean transfers.
    stream->CR |= (msize << DMA_SxCR_MSIZE_Pos);

    // Enable circular mode if requested (CIRC bit, bit 8).
    // In circular mode the DMA restarts from the beginning of the buffer automatically after reaching the end.
    if (circular) stream->CR |= DMA_SxCR_CIRC;

    
    if (pinc) stream->CR |= DMA_SxCR_PINC;                           // Enable peripheral address increment if requested (PINC bit, bit 9).

    // Enable memory address increment if requested (MINC bit, bit 10).
    // Usually enabled, so consecutive samples are stored in consecutive positions of the buffer.
    if (minc) stream->CR |= DMA_SxCR_MINC;

}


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
DMA_Stream_TypeDef* dma_get_stream(dma_t dma_idx, uint8_t stream_idx)
{
    if (dma_idx >= DMA_SIZE) return 0;   // Validate DMA index
    if (stream_idx > 7) return 0;        // Validate stream index (0-7)

    switch (dma_idx)
    {
    case DMA_1:
        switch (stream_idx)
        {
            case 0: return DMA1_Stream0;
            case 1: return DMA1_Stream1;
            case 2: return DMA1_Stream2;
            case 3: return DMA1_Stream3;
            case 4: return DMA1_Stream4;
            case 5: return DMA1_Stream5;
            case 6: return DMA1_Stream6;
            case 7: return DMA1_Stream7;
            default: return 0;
        }

    case DMA_2:
        switch (stream_idx)
        {
            case 0: return DMA2_Stream0;
            case 1: return DMA2_Stream1;
            case 2: return DMA2_Stream2;
            case 3: return DMA2_Stream3;
            case 4: return DMA2_Stream4;
            case 5: return DMA2_Stream5;
            case 6: return DMA2_Stream6;
            case 7: return DMA2_Stream7;
            default: return 0;
        }

    default:
        return 0;
    }
}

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

void dma_start(dma_t d, uint8_t stream_idx)
{
    if (d >= DMA_SIZE || stream_idx > 7) return;   // Validate indices

    DMA_Stream_TypeDef *stream = dma_get_stream(d, stream_idx);     // Get the pointer to the selected stream.
    if (stream == 0) return;                                        // Validate ff the stream pointer is valid 

    // Set the EN bit to enable the stream.
    // The DMA will start transferring as soon as the peripheral generates
    // a request (or immediately if the stream was configured for M->M).
    stream->CR |= DMA_SxCR_EN;
}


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

void dma_stop(dma_t d, uint8_t stream_idx)
{
    if (d >= DMA_SIZE || stream_idx > 7) return;   // Validate indices

    DMA_Stream_TypeDef *stream = dma_get_stream(d, stream_idx);     // Get the pointer to the selected stream.
    if (stream == 0) return;                                        // Validate ff the stream pointer is valid 

    // Set the EN bit to enable the stream.
    // The DMA will start transferring as soon as the peripheral generates
    // a request (or immediately if the stream was configured for M->M).
    stream->CR &= ~DMA_SxCR_EN;
}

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
void dma_enableInterrupts(dma_t d, uint8_t stream_idx)
{
    if (d >= DMA_SIZE || stream_idx > 7) return;

    DMA_Stream_TypeDef *stream = dma_get_stream(d, stream_idx);
    if (stream == 0) return;

    stream->CR |= (1U << 4) | (1U << 2);   // TCIE | HTIE

    IRQn_Type irq = (d == DMA_1)
                  ? (IRQn_Type)(DMA1_Stream0_IRQn + stream_idx)
                  : (IRQn_Type)(DMA2_Stream0_IRQn + stream_idx);
    NVIC_EnableIRQ(irq);
}

