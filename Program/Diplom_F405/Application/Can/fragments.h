#ifndef DIPLOM_CAN_FRAGMENTS_H
#define DIPLOM_CAN_FRAGMENTS_H
#include "../bench.h"

namespace CanFragments {
enum { Chunk = 6, Start = 0x80, End = 0x40, Position = 0x3f,
       LifetimeUs = 20000 };

struct Assembly {
    Packet packet;
    uint32_t started;
    uint8_t label;
    uint8_t next;
};

void reset(Assembly &state);
bool expire(Assembly &state, uint32_t now);
uint8_t encode(const Packet &packet, uint8_t label, uint8_t index, uint8_t frame[8]);
int accept(Assembly &state, const uint8_t frame[8], uint32_t dlc, uint32_t now, Packet &packet);
}
#endif
