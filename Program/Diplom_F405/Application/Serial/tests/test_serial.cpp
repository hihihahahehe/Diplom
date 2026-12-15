#include "../serial_io.h"
#include "mock/usart.h"
#include <assert.h>
#include <string.h>

USART_TypeDef u2,u3,u6;
UART_HandleTypeDef huart2,huart3,huart6;
static uint32_t now_us;
static bool de,fail_init;
uint32_t board_us(void) { return now_us; }
int HAL_UART_Init(UART_HandleTypeDef*) { return fail_init ? 1 : HAL_OK; }
void HAL_UART_DeInit(UART_HandleTypeDef *h) { h->Instance->CR1 = 0; }
void HAL_GPIO_WritePin(int,int,int state) { de = state == GPIO_PIN_SET; }
void HAL_GPIO_DeInit(int,int) {}
static void rx(USART_TypeDef &u,unsigned port,uint8_t v,unsigned flags=USART_SR_RXNE) {
    u.SR = flags;
    u.DR = v;
    serial_irq(port);
}
static unsigned send_wire(uint8_t *wire) {
    unsigned used = 0;
    while (u3.CR1 & USART_CR1_TXEIE) {
        u3.SR = USART_SR_TXE;
        serial_irq(3);
        wire[used++] = static_cast<uint8_t>(u3.DR);
        assert(de && used <= 106);
    }
    assert(de && serial_busy());
    u3.SR = USART_SR_TC;
    serial_irq(3);
    assert(!de && !serial_busy());
    return used;
}
int main() {
    Packet input = {{0,7,0,9},4}, result;
    uint8_t bytes[106];
    console_init();
    rx(u6,6,'X');
    assert(console_get() == 'X' && console_get() == -1);
    rx(u6,6,'A',USART_SR_ORE);
    assert(console_get() == -2);
    console_write("OK");
    for (unsigned i=0;i<2;++i) {
        u6.SR=USART_SR_TXE; serial_irq(6);
        assert(u6.DR == static_cast<unsigned>("OK"[i]));
    }
    assert(serial_open(Rs485,Sender,115200)==Ok);
    assert(serial_send(&input)==Ok && de && serial_busy());
    assert(serial_send(&input)==Busy && serial_set_raw(1)==Busy);
    unsigned used=send_wire(bytes);
    assert(used==6);
    for(unsigned i=0;i<used;++i) rx(u3,3,bytes[i]);
    assert(serial_poll(&result)==Ok && result.size==4 && !memcmp(input.bytes,result.bytes,4));
    for(unsigned i=0;i<260;++i) rx(u3,3,2);
    assert(serial_poll(&result)==Overflow && result.size==0);
    rx(u3,3,4); rx(u3,3,0);
    for(unsigned i=0;i<used;++i) rx(u3,3,bytes[i]);
    assert(serial_poll(&result)==Ok);
    now_us=0xfffff800U;
    assert(serial_send(&input)==Ok);
    now_us+=100000;
    assert(serial_poll(&result)==Timeout && !de);
    assert(serial_set_raw(1)==Ok);
    assert(serial_send(&input)==Ok && send_wire(bytes)==4);
    assert(!memcmp(bytes,input.bytes,4));
    for(unsigned i=0;i<4;++i) rx(u3,3,bytes[i]);
    assert(serial_poll(&result)==Ok && result.size==4 && !memcmp(result.bytes,bytes,4));
    serial_close();
    assert(serial_open(Uart,Test,57600)==Ok && huart2.Init.Mode==UART_MODE_RX);
    assert(serial_send(&input)==Unsupported);
    assert(serial_monitor_start(1)==Ok && serial_busy());
    assert(serial_monitor_clear()==Busy && serial_set_raw(1)==Busy);
    now_us=0xffffffffU;
    for (unsigned i=0;i<used;++i) {
        rx(u2,2,static_cast<uint8_t>(i==0 ? 2 : i==used-1 ? 0 : 1));
        ++now_us;
    }
    rx(u2,2,4); rx(u2,2,0); // A code that runs past the delimiter.
    rx(u2,2,0,USART_SR_ORE | USART_SR_RXNE);
    rx(u2,2,0); // Restore the COBS boundary after the overrun.
    for (unsigned i=0;i<MonitorCapacity;++i) rx(u2,2,0);
    MonitorStats monitor;
    serial_monitor_stats(&monitor);
    assert(monitor.running && monitor.frames==1 && monitor.framing_errors==1);
    assert(monitor.uart_errors==1 && monitor.overruns==1 && monitor.dropped==used+3);
    assert(serial_poll(&result)==Empty && serial_send(&input)==Unsupported);
    assert(!(u2.CR1 & (USART_CR1_TXEIE | USART_CR1_TCIE)));
    assert(serial_monitor_stop()==Ok && !serial_busy());
    uint32_t timestamp;
    uint8_t sample;
    assert(serial_monitor_sample(0,&timestamp,&sample)==Ok && timestamp==0xffffffffU && sample==2);
    assert(serial_monitor_sample(1,&timestamp,&sample)==Ok && timestamp==0 && sample==1);
    rx(u2,2,0x55);
    serial_monitor_stats(&monitor);
    assert(!monitor.running && monitor.bytes==MonitorCapacity+used+3);
    assert(serial_monitor_start(0)==Ok);
    rx(u2,2,0); rx(u2,2,0xff);
    assert(serial_monitor_stop()==Ok);
    serial_monitor_stats(&monitor);
    assert(!monitor.cobs && monitor.bytes==2 && !monitor.frames);
    assert(serial_monitor_clear()==Ok);
    serial_close();
    fail_init=true;
    assert(serial_open(Rs485,Receiver,115200)==Error && !de);
    console_write("Z"); u6.SR=USART_SR_TXE; serial_irq(6);
    assert(u6.DR=='Z');
}
