#include "Microphone.h"
#include <cstring>

namespace
{
    Microphone* activeMicrophone = nullptr;
}

extern "C" void GPDMA1_Channel0_IRQHandler(void)
{
    if (activeMicrophone != nullptr)
    {
        activeMicrophone->handleDmaInterrupt();
    }
}

namespace
{
    // Канал ADC1 для вывода; false - у вывода нет входа ADC1
    bool findChannel(const Pin& input, uint32_t& channel)
    {
        struct Entry { GPIO_TypeDef* port; uint16_t pin; uint32_t channel; };

        static const Entry table[] =
        {
            { GPIOC, GPIO_PIN_0, ADC_CHANNEL_1 },
            { GPIOC, GPIO_PIN_1, ADC_CHANNEL_2 },
            { GPIOC, GPIO_PIN_2, ADC_CHANNEL_3 },
            { GPIOC, GPIO_PIN_3, ADC_CHANNEL_4 },
            { GPIOA, GPIO_PIN_0, ADC_CHANNEL_5 },
            { GPIOA, GPIO_PIN_1, ADC_CHANNEL_6 },
            { GPIOA, GPIO_PIN_2, ADC_CHANNEL_7 },
            { GPIOA, GPIO_PIN_3, ADC_CHANNEL_8 },
            { GPIOA, GPIO_PIN_4, ADC_CHANNEL_9 },
            { GPIOA, GPIO_PIN_5, ADC_CHANNEL_10 },
            { GPIOA, GPIO_PIN_6, ADC_CHANNEL_11 },
            { GPIOA, GPIO_PIN_7, ADC_CHANNEL_12 },
            { GPIOB, GPIO_PIN_0, ADC_CHANNEL_15 },
            { GPIOB, GPIO_PIN_1, ADC_CHANNEL_16 },
        };

        for (const Entry& entry : table)
        {
            if (entry.port == input.port && entry.pin == input.pin)
            {
                channel = entry.channel;
                return true;
            }
        }

        return false;
    }
}

bool Microphone::initializeADC(uint32_t adcChannel)
{
    // Без этого аналоговая часть остаётся изолированной и АЦП
    // не выставляет флаг готовности.
    __HAL_RCC_PWR_CLK_ENABLE();
    SET_BIT(PWR->SVMCR, PWR_SVMCR_ASV);

    __HAL_RCC_ADC12_CLK_ENABLE();

    hadc.Instance = ADC1;

    hadc.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV2;   // 16 МГц / 2
    hadc.Init.Resolution = ADC_RESOLUTION_14B;
    hadc.Init.GainCompensation = 0;
    hadc.Init.ScanConvMode = ADC_SCAN_DISABLE;
    hadc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    hadc.Init.LowPowerAutoWait = DISABLE;
    hadc.Init.LowPowerAutoPowerOff = DISABLE;
    hadc.Init.ContinuousConvMode = DISABLE;
    hadc.Init.NbrOfConversion = 1;
    hadc.Init.DiscontinuousConvMode = DISABLE;
    hadc.Init.ExternalTrigConv = ADC_EXTERNALTRIG_T6_TRGO;
    hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
    hadc.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    hadc.Init.OversamplingMode = DISABLE;
    hadc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DMA_CIRCULAR;

    if (HAL_ADC_Init(&hadc) != HAL_OK)
    {
        errorStage = 1;
        return false;
    }

    ADC_ChannelConfTypeDef channel = {};

    channel.Channel = adcChannel;
    channel.Rank = ADC_REGULAR_RANK_1;
    channel.SamplingTime = ADC_SAMPLETIME_68CYCLES;
    channel.SingleDiff = ADC_SINGLE_ENDED;
    channel.OffsetNumber = ADC_OFFSET_NONE;
    channel.Offset = 0;

    if (HAL_ADC_ConfigChannel(&hadc, &channel) != HAL_OK)
    {
        errorStage = 2;
        return false;
    }

    if (HAL_ADCEx_Calibration_Start(&hadc, ADC_CALIB_OFFSET,
        ADC_SINGLE_ENDED) != HAL_OK)
    {
        errorStage = 3;
        return false;
    }

    return true;
}

// GPDMA1, канал 0: ADC1->DR -> dmaBuffer по кругу.
// Настраивается регистрами, чтобы не тянуть в проект HAL DMA.
void Microphone::initializeDMA()
{
    __HAL_RCC_GPDMA1_CLK_ENABLE();

    DMA_Channel_TypeDef* dma = GPDMA1_Channel0;

    const uint32_t nodeAddress = reinterpret_cast<uint32_t>(&node);
    const uint32_t link = (nodeAddress & DMA_CLLR_LA) |
        DMA_CLLR_UB1 | DMA_CLLR_UDA | DMA_CLLR_ULL;

    node.br1 = sizeof(dmaBuffer);
    node.dar = reinterpret_cast<uint32_t>(dmaBuffer);
    node.llr = link;

    // 16 бит -> 16 бит, увеличивается только адрес приёмника
    dma->CTR1 = DMA_CTR1_SDW_LOG2_0 | DMA_CTR1_DDW_LOG2_0 | DMA_CTR1_DINC;
    dma->CTR2 = GPDMA1_REQUEST_ADC1;
    dma->CBR1 = node.br1;
    dma->CSAR = reinterpret_cast<uint32_t>(&hadc.Instance->DR);
    dma->CDAR = node.dar;
    dma->CLBAR = nodeAddress & DMA_CLBAR_LBA;
    dma->CLLR = link;

    HAL_NVIC_SetPriority(GPDMA1_Channel0_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel0_IRQn);

    __DSB();

    // Прерывания: половина буфера, весь буфер, ошибки
    dma->CCR = DMA_CCR_HTIE | DMA_CCR_TCIE |
        DMA_CCR_DTEIE | DMA_CCR_ULEIE | DMA_CCR_USEIE;
    SET_BIT(dma->CCR, DMA_CCR_EN);
}

// TIM6: событие обновления 8000 раз в секунду запускает АЦП
void Microphone::initializeTimer()
{
    __HAL_RCC_TIM6_CLK_ENABLE();

    // Делители шин равны 1, поэтому таймер тактируется как ядро
    TIM6->PSC = 0;
    TIM6->ARR = SystemCoreClock / SAMPLE_RATE - 1;
    TIM6->EGR = TIM_EGR_UG;
    TIM6->CR2 = TIM_CR2_MMS_1;   // TRGO = update
    TIM6->CR1 = TIM_CR1_CEN;
}

bool Microphone::begin(const Pin& input)
{
    uint32_t adcChannel = 0;

    if (!findChannel(input, adcChannel))
    {
        errorStage = 5;   // на этом выводе нет ADC1
        return false;
    }

    input.configure(GPIO_MODE_ANALOG);

    if (!initializeADC(adcChannel))
    {
        return false;
    }

    activeMicrophone = this;
    initializeDMA();

    // АЦП ждёт запусков от таймера
    if (HAL_ADC_Start(&hadc) != HAL_OK)
    {
        errorStage = 4;
        return false;
    }

    initializeTimer();

    return true;
}

void Microphone::handleDmaInterrupt()
{
    DMA_Channel_TypeDef* dma = GPDMA1_Channel0;
    const uint32_t status = dma->CSR;

    if (status & (DMA_CSR_DTEF | DMA_CSR_ULEF | DMA_CSR_USEF))
    {
        dma->CFCR = DMA_CFCR_DTEF | DMA_CFCR_ULEF | DMA_CFCR_USEF;
        dmaErrors = dmaErrors + 1;
    }

    if (status & DMA_CSR_HTF)
    {
        dma->CFCR = DMA_CFCR_HTF;
        processBlock(&dmaBuffer[0]);
    }

    if (status & DMA_CSR_TCF)
    {
        dma->CFCR = DMA_CFCR_TCF;
        processBlock(&dmaBuffer[BLOCK_SAMPLES]);
    }
}

void Microphone::processBlock(const uint16_t* input)
{
    if (dcAccumulator < 0)
    {
        dcAccumulator = static_cast<int32_t>(input[0]) << 8;
    }

    const uint32_t next = (head + 1) % QUEUE_BLOCKS;
    const bool full = (next == tail);

    uint16_t minimum = statMinimum;
    uint16_t maximum = statMaximum;
    uint32_t levelAccumulator = 0;

    for (uint32_t i = 0; i < BLOCK_SAMPLES; i++)
    {
        const uint16_t raw = input[i];

        if (raw < minimum) minimum = raw;
        if (raw > maximum) maximum = raw;

        // Убираем постоянную составляющую (около 1,25 В у MAX9814)
        const int32_t sample = static_cast<int32_t>(raw) - (dcAccumulator >> 8);
        dcAccumulator += sample;
        int32_t cleaned = __SSAT(sample * 4, 16);

        if (noiseReductionEnabled)
        {
            // Мягкий high-pass около 45 Гц: убирает только гул и инфранизкие
            // частоты, не затрагивая тембр речи заметным образом.
            const int32_t filtered = ((highPassOutput * 247) >> 8) +
                cleaned - highPassInput;
            highPassInput = cleaned;
            highPassOutput = filtered;
            cleaned = filtered;
        }

        levelAccumulator += static_cast<uint32_t>(cleaned < 0 ? -cleaned : cleaned);
        if (!full) queue[head][i] = static_cast<int16_t>(__SSAT(cleaned, 16));
    }

    if (noiseReductionEnabled)
    {
        const uint32_t level = levelAccumulator / BLOCK_SAMPLES;
        const uint32_t threshold = noiseFloor + (noiseFloor >> 1) + 32;

        // Gate срабатывает только после 160 мс непрерывной тишины. Короткие
        // паузы и тихие окончания слов больше не вызывают прерывание звука.
        if (level < threshold)
        {
            if (quietBlocks < 8) quietBlocks++;
        }
        else
        {
            quietBlocks = 0;
        }
        const int32_t targetGain = quietBlocks >= 8 ? 192 : 256;

        // Медленная адаптация уровня фона, без подстройки под громкую речь.
        if (level < noiseFloor * 4)
            noiseFloor = (noiseFloor * 63 + level + 32) >> 6;

        if (!full)
        {
            for (uint32_t i = 0; i < BLOCK_SAMPLES; i++)
            {
                // Максимум 25% подавления и плавный переход за ~8 мс.
                if (gainQ8 < targetGain) gainQ8++;
                else if (gainQ8 > targetGain) gainQ8--;
                queue[head][i] = static_cast<int16_t>(
                    (static_cast<int32_t>(queue[head][i]) * gainQ8) >> 8);
            }
        }
    }

    statMinimum = minimum;
    statMaximum = maximum;
    statSamples = statSamples + BLOCK_SAMPLES;

    if (full)
    {
        droppedBlocks = droppedBlocks + 1;
    }
    else
    {
        __DMB();
        head = next;
    }
}

bool Microphone::read(int16_t(&out)[BLOCK_SAMPLES])
{
    if (tail == head)
    {
        return false;
    }

    __DMB();
    std::memcpy(out, queue[tail], sizeof(out));
    __DMB();
    tail = (tail + 1) % QUEUE_BLOCKS;

    return true;
}

Microphone::Stats Microphone::takeStats()
{
    Stats stats;

    __disable_irq();
    stats.minimum = statMinimum;
    stats.maximum = statMaximum;
    stats.samples = statSamples;
    stats.dc = dcAccumulator < 0
        ? 0 : static_cast<uint16_t>(dcAccumulator >> 8);
    statMinimum = 0xFFFF;
    statMaximum = 0;
    statSamples = 0;
    __enable_irq();

    return stats;
}