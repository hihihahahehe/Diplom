#ifndef DIPLOM_SERIAL_IO_H
#define DIPLOM_SERIAL_IO_H
#include "../bench.h"
#ifdef __cplusplus
extern "C" {
#endif
void serial_irq(unsigned port);
int serial_set_raw(int enabled);
void console_losses(uint32_t *rx_events, uint32_t *tx_messages);
enum { MonitorCapacity = 64 };
typedef struct {
    uint32_t started_us, stopped_us, bytes, frames, framing_errors, uart_errors, overruns;
    uint32_t stored, dropped;
    int running, cobs;
} MonitorStats;
int serial_monitor_start(int cobs);
int serial_monitor_stop(void);
int serial_monitor_clear(void);
void serial_monitor_stats(MonitorStats *stats);
int serial_monitor_sample(unsigned index, uint32_t *timestamp, uint8_t *byte);
unsigned console_tx_space(void);
#ifdef __cplusplus
}
#endif
#endif
