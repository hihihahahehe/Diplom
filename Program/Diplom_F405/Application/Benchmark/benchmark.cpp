#include "benchmark.h"
#include <string.h>

namespace {
const uint32_t period_us = 50000;
const uint32_t deadline_us = 20000;
const uint32_t limit = 1000000;

struct Distribution {
    uint32_t count, minimum, maximum;
    uint64_t sum;
    void add(uint32_t value) {
        if (count == 0 || value < minimum) minimum = value;
        if (count == 0 || value > maximum) maximum = value;
        ++count;
        sum += value;
    }
};

struct Run {
    int link, profile;
    uint32_t id, speed, target, attempted, sent, accepted, rejected, errors, timeouts;
    uint32_t last_tick, attempt_tick;
    uint64_t elapsed, object_total;
    bool running, in_flight, submitted, stopped;
    Distribution rtt, create, verify;
};
Run run;
uint32_t next_count = 1;
uint32_t serial_id;

void tick(uint32_t now) {
    run.elapsed += (uint32_t)(now - run.last_tick);
    run.last_tick = now;
}
void number(BenchmarkEmit emit, uint64_t value) {
    char buf[21];
    char *p = buf + sizeof(buf) - 1;
    *p = 0;
    do {
        *--p = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    emit(p);
}
void field(BenchmarkEmit emit, uint64_t value) {
    emit(",");
    number(emit, value);
}
void distribution(BenchmarkEmit emit, const Distribution &d) {
    field(emit, d.count);
    if (!d.count) {
        emit(",,,,");
        return;
    }
    field(emit, d.minimum);
    field(emit, d.maximum);
    field(emit, d.sum);
    field(emit, d.sum / d.count);
    unsigned fraction = (unsigned)(((d.sum % d.count) * 1000) / d.count);
    char digits[5] = { '.', (char)('0' + fraction / 100),
                      (char)('0' + fraction / 10 % 10),
                      (char)('0' + fraction % 10), 0 };
    emit(digits);
}
}

void benchmark_reset(void) {
    memset(&run, 0, sizeof(run));
    next_count = 1;
}
int benchmark_count(uint32_t n) {
    if (run.running) return Busy;
    if (!n || n > limit) return Error;
    next_count = n;
    return Ok;
}
int benchmark_start(int role, int link, int profile, uint32_t speed, uint32_t now) {
    if (run.running) return Busy;
    if (role != Sender || link < Uart || link > Can || profile < Base ||
        profile > Ascon || !speed) return Error;
    memset(&run, 0, sizeof(run));
    if (++serial_id == 0) ++serial_id;
    run.id = serial_id;
    run.target = next_count;
    run.speed = speed;
    run.link = link;
    run.profile = profile;
    run.running = true;
    run.last_tick = now;
    return Ok;
}
int benchmark_running(void) { return run.running; }
void benchmark_stop(void) {
    if (!run.running) return;
    tick(board_us());
    run.running = false;
    run.in_flight = false;
    run.stopped = true;
}
int benchmark_due(uint32_t now) {
    if (!run.running) return 0;
    tick(now);
    if (run.in_flight || (run.attempted && now - run.attempt_tick < period_us))
        return 0;
    run.in_flight = true;
    run.submitted = false;
    run.attempt_tick = now;
    ++run.attempted;
    return 1;
}
int benchmark_expired(uint32_t now) {
    return run.running && run.in_flight && now - run.attempt_tick >= deadline_us;
}
void benchmark_sent(uint32_t now, uint16_t bytes) {
    if (!run.running || !run.in_flight || run.submitted) return;
    tick(now);
    run.submitted = true;
    ++run.sent;
    run.object_total += bytes;
}
void benchmark_reject_observed(void) {
    if (run.running && run.in_flight && run.submitted) ++run.rejected;
}
void benchmark_finish(int outcome, uint32_t now) {
    if (!run.running || !run.in_flight) return;
    tick(now);
    switch (outcome) {
    case BM_ACCEPT:
        if (!run.submitted) { ++run.errors; break; }
        ++run.accepted;
        run.rtt.add(now - run.attempt_tick);
        break;
    case BM_REJECT: ++run.rejected; break;
    case BM_TIMEOUT: ++run.timeouts; break;
    default: ++run.errors; break;
    }
    run.in_flight = false;
    if (run.attempted == run.target) run.running = false;
}
void benchmark_crypto(uint32_t cycles) {
    if (run.in_flight && benchmark_clock_available()) run.create.add(cycles);
}
void benchmark_crypto_verify(uint32_t cycles) {
    if (run.in_flight && benchmark_clock_available()) run.verify.add(cycles);
}
void benchmark_status(BenchmarkEmit emit) {
    if (!emit) return;
    emit(run.running ? "running" : (run.id ? (run.stopped ? "stopped" : "complete") : "idle"));
    emit(" count="); number(emit, run.running ? run.target : next_count);
    emit(" attempts="); number(emit,run.attempted);
    emit(" accepted="); number(emit,run.accepted);
    emit("\r\n");
}
void benchmark_csv(BenchmarkEmit emit, const LinkStats *delta) {
    static const char *const links[] = {"none","uart","rs485","spi1","spi2","i2c","can"};
    static const char *const profiles[] = {"none","base","hmac","ascon"};
    if (!emit) return;
    if (run.running) { emit("ERR busy\r\n"); return; }
    emit("run_id,firmware,profile,role,transport,bus_speed_bps,payload_bytes,iterations,attempts,sent,received,accepted,rejected,timeouts,errors,elapsed_us,object_bytes,transport_data_bytes,frames,retry_count,handler_count,state,clock_valid,read_overhead_cycles");
    emit(",rtt_count,rtt_min_us,rtt_max_us,rtt_sum_us,rtt_mean_us");
    emit(",form_count,form_min_cycles,form_max_cycles,form_sum_cycles,form_mean_cycles");
    emit(",verify_count,verify_min_cycles,verify_max_cycles,verify_sum_cycles,verify_mean_cycles\r\n");
    if (!run.id) return;
    number(emit,run.id);
    emit(",0.2.0-rc.1,"); emit(profiles[run.profile]);
    emit(",sender,"); emit(links[run.link]);
    field(emit,run.speed); field(emit,4); field(emit,run.target); field(emit,run.attempted);
    field(emit,run.sent);
    if (delta) field(emit,delta->rx); else emit(",");
    field(emit,run.accepted); field(emit,run.rejected); field(emit,run.timeouts);
    field(emit,run.errors); field(emit,run.elapsed); field(emit,run.object_total);
    if (delta) { field(emit,delta->bytes); field(emit,delta->frames); } else emit(",,");
    emit(",,,"); emit(run.stopped ? "stopped" : "complete");
    field(emit,benchmark_clock_available() ? 1 : 0);
    if (benchmark_clock_available()) field(emit,benchmark_clock_overhead()); else emit(",");
    distribution(emit,run.rtt);
    distribution(emit,run.create);
    distribution(emit,run.verify);
    emit("\r\n");
}
