#include "protocol.h"
#include <string.h>
#ifndef DIPLOM_BASE_ONLY
#include "../Crypto/crypto.h"
#endif

#ifdef DIPLOM_BOARD_MARKERS
extern "C" void board_handler_mark(int on);
#endif

namespace {
enum { Hello = 0xA0, Challenge, Confirm, Ready };
enum { DataVersion = 1, Command = 1, Answer = 2, Header = 24 };
const uint32_t CandidateUs = 2000000u, RequestUs = 100000u;
void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
uint16_t get16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] << 8 | p[1]); }
void put64(uint8_t *p, uint64_t v)
{
    for (unsigned i = 8; i != 0; --i) {
        p[i-1] = (uint8_t)v;
        v >>= 8;
    }
}
uint64_t get64(const uint8_t *p)
{
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v = (v << 8) | p[i];
    return v;
}
void wipe(void *buf, unsigned n)
{
    volatile uint8_t *p = (volatile uint8_t *)buf;
    while (n--) *p++ = 0;
}
#ifndef DIPLOM_BASE_ONLY
// Public fixture shared by the laboratory images. Never provision a real key here.
const uint8_t laboratory_psk[32] = {
    0x6a,0x71,0xbc,0x39,0x2a,0x0f,0x9d,0xc1,0x9e,0x61,0x0a,0x1b,0x1c,0x2f,0x90,0x65,
    0xa2,0x2d,0xf5,0x74,0x81,0xd7,0x6b,0x03,0x7d,0x44,0x55,0xd9,0x51,0xef,0x39,0xcf
};
void prefix(uint8_t *x, int profile)
{
    memcpy(x, "F405", 4);
    x[4] = DataVersion;
    x[5] = (uint8_t)profile;
    x[6] = 1;
    x[7] = 2;
    put16(x + 8, 1);
    put16(x + 10, 2);
}
bool valid_prefix(const uint8_t *x, int profile)
{
    uint8_t expected[12];
    prefix(expected, profile);
    return memcmp(expected, x, sizeof(expected)) == 0;
}
bool derive(const uint8_t *x, uint8_t label, uint8_t *key, unsigned n)
{
    uint8_t info[45];
    memcpy(info, x, 44);
    info[44] = label;
    return crypto_hkdf(laboratory_psk, 32, info, sizeof(info), key, n) != 0;
}
bool make_proof(uint8_t type, const uint8_t *x, Packet &out)
{
    uint8_t key[32];
    if (!derive(x, type, key, sizeof(key))) return false;
    out.bytes[0] = type;
    memcpy(out.bytes + 1, x, 44);
    crypto_hmac(key, sizeof(key), out.bytes, 45, out.bytes + 45);
    wipe(key, sizeof(key));
    out.size = 77;
    return true;
}
bool proof_ok(const Packet &in)
{
    Packet expected;
    return make_proof(in.bytes[0], in.bytes + 1, expected)
        && crypto_equal(in.bytes + 45, expected.bytes + 45, 32);
}
#endif
bool enabled(int profile)
{
    if (profile == Base) return true;
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_ASCON_ONLY)
    if (profile == Hmac) return true;
#endif
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_NO_ASCON)
    if (profile == Ascon) return true;
#endif
    return false;
}
}

Protocol::Protocol()
    : role(Idle), profile(Unselected), timeout_count(0), inactivity_timeout_us(60000000u), handler_count(0),
      next_id(0), completed_id(0), register_level(0)
{
    close();
}

void Protocol::clear_candidate()
{
    phase = None;
    wipe(candidate, sizeof(candidate));
}
void Protocol::close()
{
    established = pending = rx_seen = false;
    tx_next = rx_high = 0;
    pending_id = pending_level = 0;
    active_time = candidate_time = request_time = 0;
    wipe(context, sizeof(context));
    wipe(tx_key, sizeof(tx_key));
    wipe(rx_key, sizeof(rx_key));
    memset(sid, 0, sizeof(sid));
    clear_candidate();
}
void Protocol::configure(int r, int p)
{
    close();
    role = r;
    profile = p;
    if (role == Receiver && profile == Base) install(0);
}
bool Protocol::install(const uint8_t *x)
{
    if (profile != Base) {
#ifndef DIPLOM_BASE_ONLY
        uint8_t digest[32], keys[2][32];
        unsigned n = profile == Ascon ? 16u : 32u;
        memset(keys, 0, sizeof(keys));
        if (!derive(x, 0xD1, keys[0], n) || !derive(x, 0xD2, keys[1], n)) {
            wipe(keys, sizeof(keys));
            return false;
        }
        crypto_sha256(x, 44, digest);
        // Reject SID collisions and prohibit resetting counters under identical keys.
        if (established && memcmp(sid, digest, 8) == 0) {
            wipe(keys, sizeof(keys));
            return false;
        }
        memcpy(sid, digest, 8);
        memcpy(context, x, 44);
        memcpy(tx_key, keys[role == Sender ? 0 : 1], 32);
        memcpy(rx_key, keys[role == Sender ? 1 : 0], 32);
        wipe(keys, sizeof(keys));
#else
        (void)x;
        return false;
#endif
    }
    tx_next = rx_high = 0;
    next_id = 0;
    pending = rx_seen = false;
    established = true;
    active_time = board_us();
    return true;
}
bool Protocol::set_inactivity_timeout(uint32_t seconds)
{
    // TIM2 is a 32-bit microsecond counter; cap the interval below one full wrap.
    if (seconds < 1u || seconds > 3600u) return false;
    inactivity_timeout_us = seconds * 1000000u;
    return true;
}
uint32_t Protocol::inactivity_seconds() const
{
    if (!established || profile == Base) return 0;
    return (board_us() - active_time) / 1000000u;
}
void Protocol::tick()
{
    const uint32_t now = board_us();
    if (phase != None && now - candidate_time >= CandidateUs) {
        clear_candidate();
        ++timeout_count;
    }
    if (pending && now - request_time >= RequestUs) {
        pending = false;
        ++timeout_count;
    }
    if (established && profile != Base && now - active_time >= inactivity_timeout_us) {
        close();
        ++timeout_count;
    }
}
int Protocol::start(Packet &out)
{
    out.size = 0;
    tick();
    if (role != Sender || !enabled(profile)) return Unsupported;
    if (pending || phase != None) return Busy;
    if (profile == Base) {
        if (!established) install(0);
        return Ok;
    }
#ifndef DIPLOM_BASE_ONLY
    // Sender closes the old session when beginning a new one, including RNG failure.
    close();
    prefix(candidate, profile);
    if (board_random(candidate + 12) != Ok) {
        clear_candidate();
        return Error;
    }
    candidate_time = board_us();
    phase = AwaitChallenge;
    return retry(out);
#else
    return Unsupported;
#endif
}
int Protocol::retry(Packet &out) const
{
    out.size = 0;
#ifndef DIPLOM_BASE_ONLY
    if (role != Sender || board_us() - candidate_time >= CandidateUs) return Error;
    if (phase == AwaitChallenge) {
        out.bytes[0] = Hello;
        memcpy(out.bytes + 1, candidate, 28);
        out.size = 29;
        return Ok;
    }
    if (phase == AwaitReady) return make_proof(Confirm, candidate, out) ? Ok : Error;
#endif
    return Error;
}
int Protocol::handshake(const Packet &in, Packet &out)
{
#ifndef DIPLOM_BASE_ONLY
    if (profile == Base || !enabled(profile)) return Unsupported;
    const uint8_t type = in.bytes[0];
    const uint8_t *x = in.bytes + 1;
    if (type == Hello) {
        if (role != Receiver || in.size != 29 || !valid_prefix(x, profile)) return Error;
        if (phase == AwaitConfirm) {
            if (memcmp(candidate, x, 28) != 0) return Busy;
        } else {
            memcpy(candidate, x, 28);
            if (board_random(candidate + 28) != Ok) {
                clear_candidate();
                return Error;
            }
            candidate_time = board_us();
            phase = AwaitConfirm;
        }
        return make_proof(Challenge, candidate, out) ? Ok : Error;
    }
    if (in.size != 77 || !valid_prefix(x, profile)) return Error;
    switch (type) {
    case Challenge:
        if (role != Sender || (phase != AwaitChallenge && phase != AwaitReady)
            || memcmp(x, candidate, phase == AwaitReady ? 44u : 28u) || !proof_ok(in)) return Error;
        memcpy(candidate, x, 44);
        phase = AwaitReady;
        return make_proof(Confirm, candidate, out) ? Ok : Error;
    case Confirm:
        if (role != Receiver) return Error;
        if (established && memcmp(x, context, 44) == 0) {
            if (!proof_ok(in)) return Error;
            return make_proof(Ready, context, out) ? Ok : Error;
        }
        if (phase != AwaitConfirm || memcmp(x, candidate, 44) || !proof_ok(in)) return Error;
        if (!make_proof(Ready, candidate, out) || !install(candidate)) {
            out.size = 0;
            return Error;
        }
        clear_candidate();
        return Ok;
    case Ready:
        if (role != Sender || phase != AwaitReady || memcmp(x, candidate, 44) || !proof_ok(in)) return Error;
        if (!install(candidate)) return Error;
        clear_candidate();
        return Ok;
    default:
        return Error;
    }
#else
    (void)in;
    (void)out;
    return Unsupported;
#endif
}
bool Protocol::encode(const uint8_t body[4], Packet &out)
{
    if (!established || tx_next == ~(uint64_t)0) return false;
    uint8_t *h = out.bytes;
    h[0] = DataVersion;
    h[1] = role == Sender ? Command : Answer;
    put16(h + 2, role == Sender ? 1 : 2);
    put16(h + 4, role == Sender ? 2 : 1);
    memcpy(h + 6, sid, 8);
    put64(h + 14, tx_next++);
    put16(h + 22, 4);
    if (profile == Base) {
        memcpy(h + Header, body, 4);
        out.size = 28;
        return true;
    }
#ifndef DIPLOM_BASE_ONLY
    uint8_t input[44 + Header + 4];
    memcpy(input, context, 44);
    memcpy(input + 44, h, Header);
#ifndef DIPLOM_ASCON_ONLY
    if (profile == Hmac) {
        uint8_t mac[32];
        memcpy(input + 44 + Header, body, 4);
        crypto_hmac(tx_key, 32, input, sizeof(input), mac);
        memcpy(h + Header, body, 4);
        memcpy(h + Header + 4, mac, 16);
        out.size = 44;
        return true;
    }
#endif
#ifndef DIPLOM_NO_ASCON
    if (profile == Ascon) {
        uint8_t nonce[16] = {0};
        memcpy(nonce + 8, h + 14, 8);
        if (!crypto_seal(tx_key, nonce, input, 44 + Header, body, 4, h + Header, h + Header + 4))
            return false;
        out.size = 44;
        return true;
    }
#endif
#endif
    return false;
}
bool Protocol::decode(const Packet &in, uint8_t body[4], uint64_t &seq) const
{
    const uint8_t *h = in.bytes;
    if (in.size < Header || in.size > sizeof(in.bytes)) return false;
    const unsigned p = get16(h + 22);
    const unsigned tag = profile == Base ? 0u : 16u;
    if (p > 64 || in.size != Header + p + tag || p != 4) return false;
    if (h[0] != DataVersion || h[1] != (role == Receiver ? Command : Answer)
        || get16(h + 2) != (role == Receiver ? 1 : 2) || get16(h + 4) != (role == Receiver ? 2 : 1)
        || memcmp(h + 6, sid, 8)) return false;
    seq = get64(h + 14);
    if (profile == Base) {
        memcpy(body, h + Header, p);
        return true;
    }
#ifndef DIPLOM_BASE_ONLY
    uint8_t input[44 + Header + 4];
    memcpy(input, context, 44);
    memcpy(input + 44, h, Header);
#ifndef DIPLOM_ASCON_ONLY
    if (profile == Hmac) {
        uint8_t mac[32];
        memcpy(input + 44 + Header, h + Header, p);
        crypto_hmac(rx_key, 32, input, sizeof(input), mac);
        if (!crypto_equal(mac, h + Header + p, 16)) return false;
        memcpy(body, h + Header, p);
        return true;
    }
#endif
#ifndef DIPLOM_NO_ASCON
    if (profile == Ascon) {
        uint8_t nonce[16] = {0};
        memcpy(nonce + 8, h + 14, 8);
        return crypto_open(rx_key, nonce, input, 44 + Header, h + Header, p, body, h + Header + p) != 0;
    }
#endif
#endif
    return false;
}
int Protocol::request(uint8_t channel, uint8_t value, Packet &out)
{
    out.size = 0;
    tick();
    if (role != Sender || !established) return Error;
    if (pending || phase != None) return Busy;
    if (channel != 0 || value > 100) return Error;
    // A delayed answer cannot match a recycled ID under the same directional key.
    if (next_id > 65535u) return Overflow;
    uint8_t body[4];
    put16(body, (uint16_t)next_id);
    body[2] = channel;
    body[3] = value;
    if (!encode(body, out)) return Error;
    pending_id = (uint16_t)next_id++;
    pending_level = value;
    pending = true;
    request_time = board_us();
    return Ok;
}
int Protocol::receive(const Packet &in, Packet &out)
{
    if (&in == &out) return Error;
    out.size = 0;
    tick();
    if (!in.size || in.size > sizeof(in.bytes) || (role != Sender && role != Receiver)) return Error;
    if (in.bytes[0] >= Hello) return handshake(in, out);
    if (!established) return Error;
    uint8_t body[4];
    uint64_t seq;
    if (!decode(in, body, seq) || (profile != Base && rx_seen && seq <= rx_high)) return Error;
    const uint16_t id = get16(body);
    if (body[2] != 0 || body[3] > 100) return Error;
    if (role == Receiver) {
        // Reserve/format the acknowledgement before committing the one allowed side effect.
        if (!encode(body, out)) return Error;
#ifdef DIPLOM_BOARD_MARKERS
        board_handler_mark(1);
#endif
        register_level = body[3];
        ++handler_count;
#ifdef DIPLOM_BOARD_MARKERS
        board_handler_mark(0);
#endif
    } else {
        if (!pending || id != pending_id || body[3] != pending_level) return Error;
        completed_id = id;
        pending = false;
    }
    if (profile != Base) {
        rx_high = seq;
        rx_seen = true;
    }
    active_time = board_us();
    return Ok;
}

// Exercises real admission in isolated RAM. No driver handles, active App state or transport output.
int protocol_selftest(int profile)
{
    if (!enabled(profile)) return Unsupported;
    Protocol a, b;
    Packet q, reply, scratch;
    a.configure(Sender, profile);
    b.configure(Receiver, profile);
    if (a.start(q) != Ok) return Error;
    if (profile != Base) {
        if (b.receive(q, reply) != Ok || a.receive(reply, q) != Ok ||
            b.receive(q, reply) != Ok || a.receive(reply, q) != Ok) return Error;
    }
    if (!a.active() || !b.active() || a.request(0, 60, q) != Ok) return Error;
    if (profile != Base) {
        q.bytes[q.size-1] ^= 1;
        if (b.receive(q, reply) != Error || reply.size || b.handlers() || b.level()) return Error;
        q.bytes[q.size-1] ^= 1;
    }
    if (b.receive(q, reply) != Ok || b.handlers() != 1 || b.level() != 60 ||
        a.receive(reply, scratch) != Ok || a.waiting()) return Error;
    const int duplicate_status = b.receive(q, scratch);
    const uint32_t expected_calls = profile == Base ? 2u : 1u;
    if (duplicate_status != (profile == Base ? Ok : Error) ||
        (profile != Base && scratch.size) || b.handlers() != expected_calls || b.level() != 60)
        return Error;
    uint8_t invalid[4] = {0, 1, 1, 80};
    if (!a.encode(invalid, q) || b.receive(q, reply) != Error || reply.size || b.handlers() != expected_calls)
        return Error;
    invalid[2] = 0;
    invalid[3] = 101;
    if (!a.encode(invalid, q) || b.receive(q, reply) != Error || reply.size || b.level() != 60)
        return Error;
    b.close();
    if (a.request(0, 75, q) != Ok || b.receive(q, reply) != Error ||
        reply.size || b.handlers() != expected_calls || b.level() != 60) return Error;
    return Ok;
}
