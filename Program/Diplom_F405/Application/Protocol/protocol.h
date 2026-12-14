#ifndef DIPLOM_PROTOCOL_H
#define DIPLOM_PROTOCOL_H
#include "../bench.h"

int protocol_selftest(int profile);

class Protocol {
public:
    Protocol();
    void configure(int role, int profile);
    void close();
    int start(Packet &out);
    int retry(Packet &out) const;
    int request(uint8_t channel, uint8_t level, Packet &out);
    // in and out must be separate, caller-owned packets.
    int receive(const Packet &in, Packet &out);
    void tick();
    bool set_inactivity_timeout(uint32_t seconds);
    uint32_t inactivity_timeout_seconds() const { return inactivity_timeout_us / 1000000u; }
    uint32_t inactivity_seconds() const;
    void cancel_request() { pending = false; }
    bool active() const { return established; }
    bool waiting() const { return pending; }
    bool handshaking() const { return phase != None; }
    uint32_t handlers() const { return handler_count; }
    uint8_t level() const { return register_level; }
    uint32_t timeouts() const { return timeout_count; }
    uint16_t last_response_id() const { return completed_id; }

private:
    enum Phase { None, AwaitChallenge, AwaitConfirm, AwaitReady };
    int role, profile;
    Phase phase;
    bool established, pending, rx_seen;
    uint64_t tx_next, rx_high;
    uint32_t active_time, candidate_time, request_time, timeout_count, inactivity_timeout_us;
    uint32_t handler_count;
    uint32_t next_id;
    uint16_t pending_id, completed_id;
    uint8_t register_level, pending_level;
    uint8_t context[44], candidate[44], sid[8], tx_key[32], rx_key[32];
    void clear_candidate();
    bool install(const uint8_t x[44]);
    int handshake(const Packet &in, Packet &out);
    bool encode(const uint8_t body[4], Packet &out);
    bool decode(const Packet &in, uint8_t body[4], uint64_t &seq) const;
    friend int protocol_selftest(int profile);
    Protocol(const Protocol &);
    Protocol &operator=(const Protocol &);
};
#endif
