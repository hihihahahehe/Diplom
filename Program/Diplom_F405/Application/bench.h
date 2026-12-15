#ifndef DIPLOM_BENCH_H
#define DIPLOM_BENCH_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum BenchRole { Idle, Sender, Receiver, Test };
enum BenchLink { NoLink, Uart, Rs485, Spi1, Spi2, I2c, Can };
enum BenchProfile { Unselected, Base, Hmac, Ascon };
enum BenchResult { Ok, Busy, Timeout, Error, Overflow, Unsupported, Empty };
typedef struct { uint8_t bytes[104]; uint16_t size; } Packet;
typedef struct { uint32_t tx,rx,errors,timeouts,frames,bytes; } LinkStats;
#define LINK_API(prefix) \
 int prefix##_open(int link,int role,uint32_t speed); \
 void prefix##_close(void); \
 int prefix##_send(const Packet *p); \
 int prefix##_poll(Packet *p); \
 int prefix##_busy(void); \
 void prefix##_stats(LinkStats *s)
LINK_API(serial);
LINK_API(syncbus);
LINK_API(canbus);
int canbus_loopback(void);
void console_init(void);
int console_get(void);
void console_write(const char *text);
void console_poll(void);
uint32_t board_us(void);
int board_random(uint8_t out[16]);
void App_Init(void);
void App_Update(void);
#ifdef __cplusplus
}
#endif
#endif
