#ifndef DIPLOM_CAN_DIAG_H
#define DIPLOM_CAN_DIAG_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Snapshots of observed hardware events. LEC is sampled, not a retry counter. */
typedef struct {
    uint32_t bus_off, ack_errors, fifo_overruns, last_esr;
} CanDiagnostics;
void canbus_diagnostics(CanDiagnostics *out);
void canbus_reset_rx(void);
#ifdef __cplusplus
}
#endif
#endif
