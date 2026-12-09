#include "fragments.h"
#include <string.h>

namespace CanFragments {

void reset(Assembly &state)
{
    state.packet.size = 0;
    state.next = 0;
}

bool expire(Assembly &state, uint32_t now)
{
    if (!state.next || (uint32_t)(now - state.started) < LifetimeUs)
        return false;
    reset(state);
    return true;
}

uint8_t encode(const Packet &packet, uint8_t label, uint8_t index, uint8_t frame[8])
{
    unsigned offset = index * Chunk;
    if (packet.size > sizeof packet.bytes || offset >= packet.size)
        return 0;
    unsigned count = packet.size - offset;
    if (count > Chunk)
        count = Chunk;
    frame[0] = label;
    frame[1] = index;
    if (index == 0)
        frame[1] |= Start;
    if (offset + count == packet.size)
        frame[1] |= End;
    memcpy(frame + 2, packet.bytes + offset, count);
    return (uint8_t)(2 + count);
}

int accept(Assembly &state, const uint8_t frame[8], uint32_t dlc, uint32_t now, Packet &packet)
{
    bool timedOut = expire(state, now);
    if (dlc < 3 || dlc > 8) {
        reset(state);
        return Error;
    }
    const unsigned index = frame[1] & Position;
    const bool start = (frame[1] & Start) != 0;
    const bool end = (frame[1] & End) != 0;
    const unsigned count = dlc - 2;
    if ((start != (index == 0)) || (!end && count != Chunk)) {
        reset(state);
        return Error;
    }
    if (start) {
        if (state.next) {
            // A second first fragment cannot silently replace an unfinished object.
            reset(state);
            return Error;
        }
        state.started = now;
        state.label = frame[0];
    } else if (!state.next || frame[0] != state.label || index != state.next) {
        reset(state);
        return timedOut ? Timeout : Error;
    }
    unsigned total = state.packet.size + count;
    if (total > sizeof state.packet.bytes || (!end && total >= sizeof state.packet.bytes)) {
        reset(state);
        return Overflow;
    }
    memcpy(state.packet.bytes + state.packet.size, frame + 2, count);
    state.packet.size = (uint16_t)total;
    ++state.next;
    if (!end)
        return Empty;
    memcpy(packet.bytes, state.packet.bytes, total);
    packet.size = state.packet.size;
    reset(state);
    return Ok;
}
}
