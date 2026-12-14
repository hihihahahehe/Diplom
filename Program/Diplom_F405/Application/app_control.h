#ifndef DIPLOM_APP_CONTROL_H
#define DIPLOM_APP_CONTROL_H
#include "bench.h"
#include "Benchmark/benchmark.h"
struct AppStatus {
    int role, link, last_link, profile, raw, echo, active, handshaking, waiting, busy;
    uint32_t speed, handlers, accepted, timeouts, rejected, errors;
    uint32_t inactivity_timeout_s, session_idle_s;
    uint16_t last_response_id;
    uint8_t level;
};
void app_status(AppStatus &out);
void app_stats(LinkStats &out);
int app_clear_stats();
int app_role(int role);
int app_link(int link);
int app_speed(uint32_t speed);
int app_profile(int profile);
int app_profile_with_timeout(int profile, uint32_t timeout_seconds);
int app_session_timeout(uint32_t timeout_seconds);
int app_session_new();
int app_session_close();
int app_level(unsigned channel, unsigned level);
int app_raw_mode(bool on);
int app_raw_send(const Packet &p);
int app_echo(bool on);
int app_test_start();
int app_test_stop();
void app_export_csv(BenchmarkEmit emit);
void app_led(bool green, bool on);
void cli_poll();
#endif
