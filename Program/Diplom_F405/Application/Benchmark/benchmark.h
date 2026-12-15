#ifndef DIPLOM_BENCHMARK_H
#define DIPLOM_BENCHMARK_H

#include "../bench.h"

#ifdef __cplusplus
extern "C" {
#endif

enum BenchmarkOutcome { BM_ACCEPT, BM_REJECT, BM_TIMEOUT, BM_ERROR };
typedef void (*BenchmarkEmit)(const char *);

/* Single owner in the main loop. All timestamps are local TIM2 microseconds. */
void benchmark_reset(void);
int benchmark_count(uint32_t count);
int benchmark_start(int role, int link, int profile, uint32_t speed, uint32_t now_us);
void benchmark_stop(void);
int benchmark_running(void);
int benchmark_due(uint32_t now_us);
int benchmark_expired(uint32_t now_us);
void benchmark_sent(uint32_t now_us, uint16_t object_bytes);
void benchmark_reject_observed(void);
void benchmark_finish(int outcome, uint32_t now_us);
void benchmark_crypto(uint32_t cycles);
void benchmark_crypto_verify(uint32_t cycles);
void benchmark_status(BenchmarkEmit emit);
void benchmark_csv(BenchmarkEmit emit, const LinkStats *delta);

/* Cortex-M4 startup probe. Read overhead is reported, not subtracted. */
void benchmark_clock_init(void);
int benchmark_clock_available(void);
uint32_t benchmark_clock_overhead(void);
uint32_t benchmark_cycles(void);

#ifdef __cplusplus
}
#endif
#endif
