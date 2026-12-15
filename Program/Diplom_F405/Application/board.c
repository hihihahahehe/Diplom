#include "bench.h"
#include "main.h"
#include "tim.h"
#include <string.h>

uint32_t board_us(void) { return TIM2->CNT; }

int board_random(uint8_t out[16]) {
    uint8_t sample[16];
    unsigned i;
    uint32_t start = board_us();
    uint32_t faults = RNG_SR_CECS | RNG_SR_SECS | RNG_SR_CEIS | RNG_SR_SEIS;
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    for (i = 0; i < sizeof(sample); i += 4) {
        uint32_t status, word;
        do {
            status = RNG->SR;
            if ((status & faults) || board_us() - start >= 2000U) {
                RNG->CR = 0;
                RNG->SR = 0;
                __HAL_RCC_RNG_CLK_DISABLE();
                memset(out, 0, 16);
                return Error;
            }
        } while (!(status & RNG_SR_DRDY));
        word = RNG->DR;
        memcpy(sample+i, &word, 4);
    }
    memcpy(out, sample, sizeof(sample));
    return Ok;
}
void board_handler_mark(int on) {
    HAL_GPIO_WritePin(GPIOC, DBG4_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
uint32_t board_ms(void) { return HAL_GetTick(); }
void board_reboot(void) { NVIC_SystemReset(); }
void board_led(int green, int on) {
    HAL_GPIO_WritePin(GPIOB, green ? LED_GREEN_Pin : LED_RED_Pin,
                     on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
void board_mark(unsigned number, int on) {
    static const uint16_t pins[] = {DBG1_Pin, DBG2_Pin, DBG3_Pin};
    if (number >= 1 && number <= 3)
        HAL_GPIO_WritePin(GPIOC, pins[number-1], on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
