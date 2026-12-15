#include "benchmark.h"
#include "stm32f4xx.h"

static int available;
static uint32_t overhead;

uint32_t benchmark_cycles(void)
{
    return DWT->CYCCNT;
}

void benchmark_clock_init(void)
{
    uint32_t i, before, after, sample;
    available = 0;
    overhead = 0;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    if (DWT->CTRL & DWT_CTRL_NOCYCCNT_Msk)
        return;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    __DSB();
    __ISB();
    before = benchmark_cycles();
    for (i = 0; i < 16; ++i)
        __NOP();
    after = benchmark_cycles();
    if (!(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) || after == before)
        return;

    overhead = (uint32_t)-1;
    for (i = 0; i < 16; ++i) {
        before = benchmark_cycles();
        after = benchmark_cycles();
        sample = after - before;
        if (sample < overhead)
            overhead = sample;
    }
    available = 1;
}

int benchmark_clock_available(void) { return available; }
uint32_t benchmark_clock_overhead(void) { return overhead; }
