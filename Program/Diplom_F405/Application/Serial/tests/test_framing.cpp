#include "../framing.h"
#include <assert.h>
#include <string.h>
int main() {
    Packet input, output;
    uint8_t bytes[framing::MaxWire];
    for (unsigned n = 1; n <= sizeof(input.bytes); ++n) {
        input.size = static_cast<uint16_t>(n);
        for (unsigned pattern = 0; pattern < 3; ++pattern) {
            for (unsigned j = 0; j < n; ++j)
                input.bytes[j] = pattern == 0 ? 0 : (pattern == 1 ? 0xff : j % 3);
            unsigned len = framing::encode(input,bytes);
            assert(len == n+2 && !bytes[len-1]);
            assert(framing::decode(bytes,len-1,output) == Ok);
            assert(output.size == n && !memcmp(input.bytes,output.bytes,n));
        }
    }
    input.size = 0;
    assert(!framing::encode(input,bytes));
    input.size = sizeof(input.bytes)+1;
    assert(!framing::encode(input,bytes));
    const uint8_t bad[] = {2,0};
    assert(framing::decode(bad,sizeof(bad),output) == Error);
    assert(framing::decode(bad,1,output) == Error);
    assert(framing::decode(bytes,framing::MaxEncoded+1,output) == Error);
    framing::Ring<8> ring = {};
    for (unsigned n = 0; n < 300; ++n) {
        for (unsigned j = 0; j < 7; ++j) assert(ring.push(n+j));
        assert(!ring.push(1));
        for (unsigned j = 0; j < 7; ++j) assert(ring.pop() == int((n+j)&255));
        assert(ring.pop() == -1 && ring.free_space() == 7);
    }
}
