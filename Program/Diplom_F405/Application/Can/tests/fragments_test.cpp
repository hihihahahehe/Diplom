#include "../fragments.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace CanFragments;
int main()
{
    Assembly state = {};
    Packet source = {}, out = {};
    uint8_t frame[8] = {};
    for (unsigned i = 0; i < sizeof source.bytes; ++i)
        source.bytes[i] = (uint8_t)(i ^ 0x5a);
    for (unsigned size = 1; size <= sizeof source.bytes; ++size) {
        source.size = (uint16_t)size;
        unsigned index = 0, bytes = 0;
        while (true) {
            uint8_t dlc = encode(source, 0xab, (uint8_t)index, frame);
            assert(dlc >= 3 && dlc <= 8);
            int status = accept(state, frame, dlc, 100 + index, out);
            ++index;
            bytes += dlc;
            if (status == Ok) break;
            assert(status == Empty && index < 18);
        }
        assert(index == (size + 5)/6 && bytes == size + 2 * index);
        assert(out.size == size && memcmp(source.bytes, out.bytes, size) == 0);
        if (size == 28) assert(index == 5 && bytes == 38);
        if (size == 44) assert(index == 8 && bytes == 60);
        assert(encode(source, 1, (uint8_t)index, frame) == 0);
    }
    source.size = 104;
    uint8_t dlc = encode(source, 2, 0, frame);
    assert(accept(state, frame, dlc, 0xfffffff0U, out) == Empty);
    assert(!expire(state, 0xfffffff0U + LifetimeUs - 1));
    dlc = encode(source, 2, 1, frame);
    assert(accept(state, frame, dlc, 0xfffffff0U + LifetimeUs, out) == Timeout);
    assert(accept(state, frame, dlc, 0, out) == Error);
    dlc = encode(source, 2, 0, frame);
    assert(accept(state, frame, dlc, 0, out) == Empty);
    assert(accept(state, frame, dlc, 1, out) == Error);
    assert(accept(state, frame, dlc, 2, out) == Empty);
    dlc = encode(source, 2, 2, frame);
    assert(accept(state, frame, dlc, 3, out) == Error);
    dlc = encode(source, 2, 0, frame);
    assert(accept(state, frame, dlc, 4, out) == Empty);
    dlc = encode(source, 3, 1, frame);
    assert(accept(state, frame, dlc, 5, out) == Error);
    dlc = encode(source, 2, 0, frame);
    assert(accept(state, frame, 7, 0, out) == Error);
    assert(accept(state, frame, 2, 0, out) == Error);
    assert(accept(state, frame, 9, 0, out) == Error);
    frame[1] |= 1;
    assert(accept(state, frame, dlc, 0, out) == Error);
    for (unsigned i = 0; i < 17; ++i) {
        dlc = encode(source, 2, (uint8_t)i, frame);
        assert(accept(state, frame, dlc, i, out) == Empty);
    }
    dlc = encode(source, 2, 17, frame);
    assert(dlc == 4 && accept(state, frame, 5, 17, out) == Overflow);
    source.size = 105;
    assert(encode(source, 2, 0, frame) == 0);
    puts("CAN fragmentation: lengths 1..104 and malformed streams passed");
}
