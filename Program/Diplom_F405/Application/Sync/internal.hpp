#ifndef BENCH_SYNC_INTERNAL_HPP
#define BENCH_SYNC_INTERNAL_HPP
#include "../bench.h"
#include <string.h>
namespace sync_io {
extern LinkStats counts;
extern const uint32_t transfer_limit_us;
inline bool expired(uint32_t now,uint32_t then,uint32_t limit) {
    return static_cast<uint32_t>(now-then)>=limit;
}
inline bool valid_size(unsigned n) { return n>0 && n<=sizeof(((Packet*)0)->bytes); }
int spi_open(int link,int role,uint32_t speed);
void spi_close();
int spi_send(const Packet& p);
int spi_poll(Packet& p);
bool spi_busy();
int i2c_open(int role,uint32_t speed);
void i2c_close();
int i2c_send(const Packet& p);
int i2c_poll(Packet& p);
bool i2c_busy();
}
#endif
