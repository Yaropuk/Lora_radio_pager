#include "Speaker.h"
#include <cstring>

namespace
{
    Speaker* activeSpeaker = nullptr;

    // Ослабление: 16 бит -> 12 бит ЦАП это >> 4, ещё один сдвиг
    // оставляет запас, потому что PAM8403 сильно усиливает.
    constexpr int OUTPUT_SHIFT = 5;
}

extern "C" void GPDMA1_Channel1_IRQHandler(void)
{
    if (activeSpeaker != nullptr)
    {
        activeSpeaker->handleDmaInterrupt();
    }
}

bool Speaker::begin(const Pin& output)
{
    if (output.port != GPIOA ||
        (output.pin != GPIO_PIN_4 && output.pin != GPIO_PIN_5))
    {
        return false;
    }

    const bool second = (output.pin == GPIO_PIN_5);
    // Биты канала 2 в DAC_CR и DAC_SR сдвинуты на 16
    const uint32_t shift = second ? 16 : 0;

    output.configure(GPIO_MODE_ANALOG);

    __HAL_RCC_PWR_CLK_ENABLE();
    SET_BIT(PWR->SVMCR, PWR_SVMCR_ASV);
    __HAL_RCC_DAC1_CLK_ENABLE();
    __HAL_RCC_GPDMA1_CLK_ENABLE();

    for (uint32_t i = 0; i < 2 * BLOCK_SAMPLES; i++)
    {
        dmaBuffer[i] = MIDPOINT;
    }

    activeSpeaker = this;

    // GPDMA1, канал 1: dmaBuffer -> DAC1->DHR12R1 по кругу, 32 бита
    DMA_Channel_TypeDef* dma = GPDMA1_Channel1;

    const uint32_t nodeAddress = reinterpret_cast<uint32_t>(&node);
    const uint32_t link = (nodeAddress & DMA_CLLR_LA) |
        DMA_CLLR_UB1 | DMA_CLLR_USA | DMA_CLLR_ULL;

    node.br1 = sizeof(dmaBuffer);
    node.sar = reinterpret_cast<uint32_t>(dmaBuffer);
    node.llr = link;

    dma->CTR1 = DMA_CTR1_SDW_LOG2_1 | DMA_CTR1_DDW_LOG2_1 | DMA_CTR1_SINC;
    dma->CTR2 = (second ? GPDMA1_REQUEST_DAC1_CH2 : GPDMA1_REQUEST_DAC1_CH1) |
        DMA_CTR2_DREQ;
    dma->CBR1 = node.br1;
    dma->CSAR = node.sar;
    dma->CDAR = reinterpret_cast<uint32_t>(
        second ? &DAC1->DHR12R2 : &DAC1->DHR12R1);
    dma->CLBAR = nodeAddress & DMA_CLBAR_LBA;
    dma->CLLR = link;

    HAL_NVIC_SetPriority(GPDMA1_Channel1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel1_IRQn);

    __DSB();

    dma->CCR = DMA_CCR_HTIE | DMA_CCR_TCIE;
    SET_BIT(dma->CCR, DMA_CCR_EN);

    // DAC: запуск от TIM6 TRGO (TSEL = 5), выход с буфером
    if (second) DAC1->DHR12R2 = MIDPOINT;
    else DAC1->DHR12R1 = MIDPOINT;

    SET_BIT(DAC1->CR, (DAC_CR_TSEL1_2 | DAC_CR_TSEL1_0) << shift);
    SET_BIT(DAC1->CR, DAC_CR_EN1 << shift);
    while (!READ_BIT(DAC1->SR, DAC_SR_DAC1RDY << shift)) {}
    SET_BIT(DAC1->CR, (DAC_CR_DMAEN1 | DAC_CR_TEN1) << shift);

    return true;
}

void Speaker::clear()
{
    __disable_irq();
    head = tail;
    __enable_irq();
}

bool Speaker::write(const int16_t (&block)[BLOCK_SAMPLES])
{
    const uint32_t next = (head + 1) % QUEUE_BLOCKS;

    if (next == tail)
    {
        return false;
    }

    std::memcpy(queue[head], block, sizeof(block));
    __DMB();
    head = next;

    return true;
}

// Заполнить освободившуюся половину буфера. Нет данных - тишина.
void Speaker::fill(uint32_t* output)
{
    const bool empty = (head == tail);

    for (uint32_t i = 0; i < BLOCK_SAMPLES; i++)
    {
        const int32_t sample = empty ? 0 : queue[tail][i] >> OUTPUT_SHIFT;
        output[i] = static_cast<uint32_t>(MIDPOINT + sample);
    }

    if (!empty)
    {
        __DMB();
        tail = (tail + 1) % QUEUE_BLOCKS;
    }
}

void Speaker::handleDmaInterrupt()
{
    DMA_Channel_TypeDef* dma = GPDMA1_Channel1;
    const uint32_t status = dma->CSR;

    if (status & DMA_CSR_HTF)
    {
        dma->CFCR = DMA_CFCR_HTF;
        fill(&dmaBuffer[0]);
    }

    if (status & DMA_CSR_TCF)
    {
        dma->CFCR = DMA_CFCR_TCF;
        fill(&dmaBuffer[BLOCK_SAMPLES]);
    }
}
