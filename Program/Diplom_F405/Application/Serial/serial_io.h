#ifndef DIPLOM_SERIAL_IO_H
#define DIPLOM_SERIAL_IO_H
#include "../bench.h"
#ifdef __cplusplus
extern "C" {
#endif
void serial_irq(unsigned port);
int serial_set_raw(int enabled);
void console_losses(uint32_t *rx_events, uint32_t *tx_messages);
#ifdef __cplusplus
}
#endif
#endif
