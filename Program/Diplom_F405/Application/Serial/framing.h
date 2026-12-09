#ifndef DIPLOM_SERIAL_FRAMING_H
#define DIPLOM_SERIAL_FRAMING_H
#include "../bench.h"
namespace framing {
enum { MaxEncoded = sizeof(((Packet *)0)->bytes) + 1, MaxWire = MaxEncoded + 1 };
unsigned encode(const Packet &p, uint8_t out[MaxWire]);
int decode(const uint8_t *src, unsigned len, Packet &p);
// Single producer and single consumer. Storage publication and index updates
// are protected by a bounded interrupt mask in foreground callers.
template<unsigned N> struct Ring {
    uint8_t data[N];
    volatile unsigned head, tail;
    unsigned free_space() const { return (tail - head - 1U) & (N-1U); }
    bool push(uint8_t v) {
        typedef char power_of_two[(N >= 2 && !(N & (N-1))) ? 1 : -1];
        (void)sizeof(power_of_two);
        unsigned next = (head + 1U) & (N-1U);
        if (next == tail) return false;
        data[head] = v;
        head = next;
        return true;
    }
    int pop() {
        if (tail == head) return -1;
        uint8_t v = data[tail];
        tail = (tail + 1U) & (N-1U);
        return v;
    }
    void clear() { tail = head; }
};
}
#endif
