#include "framing.h"
namespace framing {
unsigned encode(const Packet &p, uint8_t out[MaxWire]) {
    if (!p.size || p.size > sizeof(p.bytes)) return 0;
    unsigned code_pos = 0, pos = 1;
    for (unsigned i = 0; i < p.size; ++i) {
        if (p.bytes[i]) out[pos++] = p.bytes[i];
        else {
            out[code_pos] = static_cast<uint8_t>(pos - code_pos);
            code_pos = pos++;
        }
    }
    out[code_pos] = static_cast<uint8_t>(pos - code_pos);
    out[pos++] = 0;
    return pos;
}
int decode(const uint8_t *src, unsigned len, Packet &p) {
    p.size = 0;
    if (!len || len > MaxEncoded) return Error;
    unsigned pos = 0, used = 0;
    while (pos < len) {
        unsigned code = src[pos++];
        if (!code || code - 1 > len - pos) return Error;
        for (unsigned i = 1; i < code; ++i) {
            if (!src[pos] || used >= sizeof(p.bytes)) return Error;
            p.bytes[used++] = src[pos++];
        }
        if (pos < len) {
            if (used >= sizeof(p.bytes)) return Overflow;
            p.bytes[used++] = 0;
        }
    }
    if (!used) return Error;
    p.size = static_cast<uint16_t>(used);
    return Ok;
}
}
