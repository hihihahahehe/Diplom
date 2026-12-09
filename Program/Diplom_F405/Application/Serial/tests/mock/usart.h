#ifndef SERIAL_MOCK_USART_H
#define SERIAL_MOCK_USART_H
#include <stdint.h>
struct USART_TypeDef { uint32_t SR,DR,CR1; };
extern USART_TypeDef u2,u3,u6;
#define USART2 (&u2)
#define USART3 (&u3)
#define USART6 (&u6)
struct UART_HandleTypeDef {
    USART_TypeDef *Instance;
    struct { uint32_t BaudRate,WordLength,StopBits,Parity,Mode,HwFlowCtl,OverSampling; } Init;
};
extern UART_HandleTypeDef huart2,huart3,huart6;
enum { HAL_OK, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_RX,
       UART_MODE_TX_RX, UART_HWCONTROL_NONE, UART_OVERSAMPLING_16 };
enum { USART_SR_PE=1, USART_SR_FE=2, USART_SR_NE=4, USART_SR_ORE=8,
       USART_SR_RXNE=32, USART_SR_TC=64, USART_SR_TXE=128,
       USART_CR1_TXEIE=128, USART_CR1_RXNEIE=32, USART_CR1_TCIE=64 };
enum { GPIO_PIN_RESET=0, GPIO_PIN_SET=1, GPIOA=1, GPIOB=2, GPIO_PIN_2=4, GPIO_PIN_10=1024,
       RS485_DIR_GPIO_Port=GPIOA, RS485_DIR_Pin=256 };
inline uint32_t __get_PRIMASK() { return 0; }
inline void __disable_irq() {}
inline void __set_PRIMASK(uint32_t) {}
inline void __DMB() {}
int HAL_UART_Init(UART_HandleTypeDef *);
void HAL_UART_DeInit(UART_HandleTypeDef *);
void HAL_GPIO_WritePin(int,int,int);
void HAL_GPIO_DeInit(int,int);
#endif
