#pragma once

#include "../common/Pin.h"

// DAC1 -> вход усилителя PAM8403. Только PA4 (канал 1) или PA5 (канал 2).
// Использует тот же TIM6, что и микрофон (8 кГц), поэтому
// begin() вызывается после Microphone::begin().
class Speaker
{
public:
    static constexpr uint32_t BLOCK_SAMPLES = 160;   // 20 мс

    bool begin(const Pin& output);

    // Поставить блок PCM в очередь. false - очередь полна.
    bool write(const int16_t (&block)[BLOCK_SAMPLES]);

    // Выбросить всё, что ещё не проиграно
    void clear();

    // true - очередь отдана в DMA
    bool isIdle() const { return head == tail; }

    // Вызывается только из прерывания DMA
    void handleDmaInterrupt();

private:
    static constexpr uint32_t QUEUE_BLOCKS = 16;     // запас, пока рисуется экран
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
