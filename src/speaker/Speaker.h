#pragma once

#include "stm32u5xx_hal.h"

// PA4 (DAC1_OUT1) -> вход усилителя PAM8403.
// Использует тот же TIM6, что и микрофон (8 кГц), поэтому
// begin() вызывается после Microphone::begin().
class Speaker
{
public:
    static constexpr uint32_t BLOCK_SAMPLES = 160;   // 20 мс

    void begin();

    // Поставить блок PCM в очередь. false - очередь полна.
    bool write(const int16_t(&block)[BLOCK_SAMPLES]);

    // true - очередь отдана в DMA
    bool isIdle() const { return head == tail; }

    // Вызывается только из прерывания DMA
    void handleDmaInterrupt();

private:
    static constexpr uint32_t QUEUE_BLOCKS = 8;
    static constexpr uint16_t MIDPOINT = 2048;       // середина 12-битного ЦАП

    // Элемент связанного списка GPDMA (для кольцевого режима)
    struct DmaNode
    {
        uint32_t br1;
        uint32_t sar;
        uint32_t llr;
    };

    alignas(16) DmaNode node = {};
    uint32_t dmaBuffer[2 * BLOCK_SAMPLES] = {};

    int16_t queue[QUEUE_BLOCKS][BLOCK_SAMPLES] = {};
    volatile uint32_t head = 0;   // пишет основной цикл
    volatile uint32_t tail = 0;   // читает прерывание

    void fill(uint32_t* output);
};