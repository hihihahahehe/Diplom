#include "../protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
namespace {
uint32_t clock_us = 0xfffff000u;
unsigned rng_calls;
bool rng_fault;
}
extern "C" uint32_t board_us(void) { return clock_us; }
extern "C" int board_random(uint8_t out[16])
{
    if (rng_fault) return Error;
    ++rng_calls;
    // Deterministic host-only challenges, never compiled into firmware.
    for (unsigned i = 0; i < 16; ++i) out[i] = (uint8_t)(rng_calls + i);
    return Ok;
}
static void establish(Protocol &a, Protocol &b, Packet &confirm)
{
    Packet hello, challenge, copy, ready;
    unsigned before = rng_calls;
    assert(a.start(hello) == Ok && hello.size == 29);
    assert(b.receive(hello, challenge) == Ok && challenge.size == 77);
    assert(b.receive(hello, copy) == Ok && !memcmp(copy.bytes, challenge.bytes, 77));
    assert(rng_calls == before + 2);
    Packet bad = challenge;
    bad.bytes[76] ^= 0x80;
    assert(a.receive(bad, confirm) == Error && !a.active() && !confirm.size);
    assert(a.receive(challenge, confirm) == Ok);
    assert(a.retry(copy) == Ok && !memcmp(copy.bytes, confirm.bytes, 77));
    assert(b.receive(confirm, ready) == Ok && b.active() && !a.active());
    assert(b.receive(confirm, copy) == Ok && !memcmp(copy.bytes, ready.bytes, 77));
    assert(a.receive(ready, copy) == Ok && a.active() && !copy.size);
}
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_NO_ASCON)
static void configured_inactivity_timeout()
{
    Protocol a, b;
    a.configure(Sender, Ascon);
    b.configure(Receiver, Ascon);
    Packet confirm;
    establish(a, b, confirm);
    assert(a.inactivity_timeout_seconds() == 60u);
    assert(b.inactivity_timeout_seconds() == 60u);
    assert(!a.set_inactivity_timeout(0));
    assert(!a.set_inactivity_timeout(3601));

    // Change the timeout on an established session without resetting its idle age.
    clock_us += 50000000u;
    a.tick();
    b.tick();
    assert(a.active() && b.active());
    assert(a.set_inactivity_timeout(3600u));
    assert(b.set_inactivity_timeout(3600u));
    assert(a.inactivity_seconds() >= 50u);

    clock_us += 3549000000u;
    a.tick();
    b.tick();
    assert(a.active() && b.active());
    clock_us += 1000000u;
    a.tick();
    b.tick();
    assert(!a.active() && !b.active());
}
#endif

static void exchange(int profile)
{
    Protocol a, b;
    a.configure(Sender, profile);
    b.configure(Receiver, profile);
    Packet q, answer, scratch, confirm;
    if (profile == Base) {
        assert(a.start(q) == Ok && !q.size);
    } else {
        establish(a, b, confirm);
    }
    assert(a.request(1, 50, q) == Error && !a.waiting());
    assert(a.request(0, 101, q) == Error && !a.waiting());
    assert(a.request(0, 0, q) == Ok && a.waiting());
    assert(q.size == (profile == Base ? 28 : 44));
    assert(a.request(0, 75, scratch) == Busy);
    assert(a.receive(q, scratch) == Error);
    assert(b.receive(q, answer) == Ok && b.handlers() == 1 && b.level() == 0);
    if (profile != Base) assert(b.receive(confirm, scratch) == Ok);
    const unsigned duplicate = profile == Base ? 1u : 0u;
    assert(b.receive(q, scratch) == (duplicate ? Ok : Error) && b.handlers() == 1u + duplicate);
    Packet altered = answer;
    altered.bytes[3] ^= 0x80;
    assert(a.receive(altered, scratch) == Error && a.waiting());
    assert(a.receive(answer, scratch) == Ok && !a.waiting());
    assert(a.receive(answer, scratch) == Error);
    assert(a.request(0, 75, q) == Ok);
    altered = q;
    altered.bytes[22] = 0xff;
    assert(b.receive(altered, scratch) == Error);
    altered = q;
    altered.bytes[6] ^= 0x40;
    assert(b.receive(altered, scratch) == Error);
    altered = q;
    if (profile == Base) altered.bytes[26] = 1;
    else altered.bytes[altered.size-1] ^= 1;
    assert(b.receive(altered, scratch) == Error);
    if (profile != Base) {
        altered = q;
        altered.bytes[21] = 255;
        assert(b.receive(altered, scratch) == Error);
        altered = q;
        altered.bytes[24] ^= 1;
        assert(b.receive(altered, scratch) == Error);
        altered = q;
        altered.size = 28;
        assert(b.receive(altered, scratch) == Error);
    }
    assert(b.handlers() == 1u + duplicate && b.level() == 0);
    assert(b.receive(q, answer) == Ok && b.handlers() == 2u + duplicate && b.level() == 75);
    clock_us += 100000u;
    assert(a.receive(answer, scratch) == Error && !a.waiting() && a.timeouts() == 1);
    assert(a.request(0, 75, q) == Ok);
    a.cancel_request();
    Packet late;
    assert(b.receive(q, late) == Ok);
    assert(a.request(0, 75, q) == Ok);
    assert(a.receive(late, scratch) == Error && a.waiting());
    assert(b.receive(q, answer) == Ok && b.handlers() == 4u + duplicate);
    assert(a.receive(answer, scratch) == Ok);
    if (profile != Base) {
        Packet old = q;
        establish(a, b, confirm);
        assert(b.receive(old, scratch) == Error && b.handlers() == 4);
        rng_fault = true;
        assert(a.start(q) == Error && !q.size && !a.active());
        rng_fault = false;
        assert(a.start(q) == Ok);
        rng_fault = true;
        assert(b.receive(q, answer) == Error && !answer.size && b.active());
        rng_fault = false;
        clock_us += 2000000u;
        a.tick();
        assert(!a.handshaking() && !a.active());
        clock_us += 60000000u;
        b.tick();
        assert(!b.active());
    }
    b.close();
    q.bytes[0] = 1;
    assert(b.receive(q, answer) == Error);
    b.configure(Test, profile);
    assert(b.start(q) == Unsupported);
}
int main()
{
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_NO_ASCON)
    configured_inactivity_timeout();
#endif
    assert(protocol_selftest(Base) == Ok);
    exchange(Base);
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_ASCON_ONLY)
    assert(protocol_selftest(Hmac) == Ok);
    exchange(Hmac);
#endif
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_NO_ASCON)
    assert(protocol_selftest(Ascon) == Ok);
    exchange(Ascon);
#endif
    puts("Protocol exchange, admission, session loss and timeout checks passed");
}
