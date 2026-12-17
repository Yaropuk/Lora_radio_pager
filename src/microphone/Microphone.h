#pragma once

#include "../common/Pin.h"

// MAX9814 -> вход ADC1 (PA0..PA7, PB0, PB1, PC0..PC3).
// TIM6 задаёт частоту дискретизации, GPDMA1 складывает отсчёты в кольцевой
// буфер, в прерывании они превращаются в блоки 16-битного PCM по 20 мс.
class Microphone
{
public:
    static constexpr uint32_t SAMPLE_RATE = 8000;
    static constexpr uint32_t BLOCK_SAMPLES = 160;   // 20 мс

    // Сырые показания АЦП (14 бит, 0..16383), накопленные с прошлого вызова
    struct Stats
    {
        uint16_t minimum;
        uint16_t maximum;
        uint16_t dc;        // постоянная составляющая
        uint32_t samples;   // сколько отсчётов пришло
    };

    bool begin(const Pin& input);

    // Забрать очередной блок PCM. false - готового блока пока нет.
    bool read(int16_t(&out)[BLOCK_SAMPLES]);

    Stats takeStats();

    // Лёгкая очистка PCM: high-pass и адаптивный noise gate. Включена по умолчанию.
    void setNoiseReduction(bool enabled)
    {
        noiseReductionEnabled = enabled;
        highPassInput = highPassOutput = 0;
        gainQ8 = 256;
        quietBlocks = 0;
    }
    bool noiseReduction() const { return noiseReductionEnabled; }

    uint32_t getDroppedBlocks() const { return droppedBlocks; }
    uint32_t getDmaErrors() const { return dmaErrors; }

    // Диагностика ошибки инициализации
    uint8_t getErrorStage() const { return errorStage; }
    uint32_t getAdcState() const { return hadc.State; }
    uint32_t getAdcCR() const { return hadc.Instance ? hadc.Instance->CR : 0; }

    // Вызывается только из прерывания DMA
    void handleDmaInterrupt();

private:
    static constexpr uint32_t QUEUE_BLOCKS = 64;     // запас 1,3 с

    // Элемент связанного списка GPDMA (для кольцевого режима)
    struct DmaNode
    {
        uint32_t br1;
        uint32_t dar;
        uint32_t llr;
    };

    ADC_HandleTypeDef hadc = {};

    alignas(16) DmaNode node = {};
    uint16_t dmaBuffer[2 * BLOCK_SAMPLES] = {};

    int16_t queue[QUEUE_BLOCKS][BLOCK_SAMPLES] = {};
    volatile uint32_t head = 0;   // пишет прерывание
    volatile uint32_t tail = 0;   // читает основной цикл

    int32_t dcAccumulator = -1;
    bool noiseReductionEnabled = true;
    int32_t highPassInput = 0;
    int32_t highPassOutput = 0;
    uint32_t noiseFloor = 128;
    int32_t gainQ8 = 256;
    uint8_t quietBlocks = 0;
    volatile uint16_t statMinimum = 0xFFFF;
    volatile uint16_t statMaximum = 0;
    volatile uint32_t statSamples = 0;

    volatile uint32_t droppedBlocks = 0;
    volatile uint32_t dmaErrors = 0;
    uint8_t errorStage = 0;

    bool initializeADC(uint32_t adcChannel);
    void initializeDMA();
    void initializeTimer();
    void processBlock(const uint16_t* input);
};