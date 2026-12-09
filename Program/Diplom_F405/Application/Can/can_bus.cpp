#include "fragments.h"
#include "can_diag.h"
#include "can.h"
#include <string.h>

namespace {
enum { RequestId = 0x321, ResponseId = 0x322, TxDeadlineUs = 20000 };
bool active;
unsigned txId, rxId;
Packet outgoing;
uint8_t label, fragmentIndex;
bool awaitingMailbox;
uint32_t queuedAt;
CanTxMsgTypeDef tx;
CanRxMsgTypeDef rx;
CanFragments::Assembly assembly;
LinkStats stats;
CanDiagnostics diag;

void disableInterrupts()
{
    CAN1->IER = 0;
    HAL_NVIC_DisableIRQ(CAN1_TX_IRQn);
    HAL_NVIC_DisableIRQ(CAN1_RX0_IRQn);
    HAL_NVIC_DisableIRQ(CAN1_RX1_IRQn);
    HAL_NVIC_DisableIRQ(CAN1_SCE_IRQn);
}

void shutdown()
{
    // HAL_CAN_DeInit only disables the clock. Reset first to cancel outstanding
    // automatic retries and expunge old FIFO/TSR state across role changes.
    disableInterrupts();
    __HAL_RCC_CAN1_FORCE_RESET();
    __HAL_RCC_CAN1_RELEASE_RESET();
    HAL_CAN_DeInit(&hcan1);
    hcan1.pTxMsg = 0;
    hcan1.pRxMsg = 0;
    HAL_NVIC_ClearPendingIRQ(CAN1_TX_IRQn);
    HAL_NVIC_ClearPendingIRQ(CAN1_RX0_IRQn);
    HAL_NVIC_ClearPendingIRQ(CAN1_RX1_IRQn);
    HAL_NVIC_ClearPendingIRQ(CAN1_SCE_IRQn);
    outgoing.size = 0;
    awaitingMailbox = false;
    CanFragments::reset(assembly);
    active = false;
}

int openController(uint32_t mode, unsigned transmitId, unsigned receiveId)
{
    CAN_FilterConfTypeDef filter;
    if (active) return Busy;
    if (HAL_RCC_GetPCLK1Freq() != 42000000U) return Unsupported;
    txId = transmitId;
    rxId = receiveId;
    hcan1.Instance = CAN1;
    hcan1.pTxMsg = &tx;
    hcan1.pRxMsg = &rx;
    hcan1.Init.Prescaler = 6;
    hcan1.Init.Mode = mode;
    hcan1.Init.SJW = CAN_SJW_1TQ;
    hcan1.Init.BS1 = CAN_BS1_11TQ;
    hcan1.Init.BS2 = CAN_BS2_2TQ;
    hcan1.Init.TTCM = DISABLE;
    hcan1.Init.ABOM = ENABLE;
    hcan1.Init.AWUM = DISABLE;
    hcan1.Init.NART = DISABLE;
    hcan1.Init.RFLM = DISABLE;
    hcan1.Init.TXFP = DISABLE;
    if (HAL_CAN_Init(&hcan1) != HAL_OK) {
        shutdown();
        return Error;
    }
    disableInterrupts();
    memset(&filter, 0, sizeof filter);
    filter.FilterIdHigh = receiveId << 5;
    filter.FilterMaskIdHigh = 0xffe0;
    filter.FilterMaskIdLow = 6; // IDE and RTR must both be zero.
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterActivation = ENABLE;
    filter.BankNumber = 14;
    if (HAL_CAN_ConfigFilter(&hcan1, &filter) != HAL_OK) {
        shutdown();
        return Error;
    }
    memset(&tx, 0, sizeof tx);
    tx.StdId = txId;
    tx.IDE = CAN_ID_STD;
    tx.RTR = CAN_RTR_DATA;
    active = true;
    return Ok;
}

int failController(int reason)
{
    if (reason == Timeout) ++stats.timeouts;
    else ++stats.errors;
    shutdown();
    return reason;
}

int serviceTx(uint32_t now)
{
    if (!outgoing.size) return Ok;
    if ((uint32_t)(now - queuedAt) >= TxDeadlineUs)
        return failController(Timeout);
    if (awaitingMailbox) {
        uint32_t status = CAN1->TSR;
        if (!(status & CAN_TSR_RQCP0)) return Ok;
        CAN1->TSR = CAN_TSR_RQCP0; // W1C. Never RMW unrelated mailboxes.
        if (!(status & CAN_TSR_TXOK0)) return failController(Error);
        awaitingMailbox = false;
        hcan1.State = HAL_CAN_STATE_READY;
        ++stats.frames;
        stats.bytes += tx.DLC;
        ++fragmentIndex;
        if (tx.Data[1] & CanFragments::End) {
            ++stats.tx;
            outgoing.size = 0;
            return Ok;
        }
    }
    // HAL 1.3.1 picks the first available mailbox. This adapter owns the
    // peripheral and permits only mailbox 0 and one hardware request in flight.
    if (!(CAN1->TSR & CAN_TSR_TME0)) return failController(Error);
    tx.DLC = CanFragments::encode(outgoing, label, fragmentIndex, tx.Data);
    if (!tx.DLC) return failController(Error);
    HAL_StatusTypeDef result = HAL_CAN_Transmit_IT(&hcan1);
    CAN1->IER = 0; // Generated MSP IRQs are disabled: completion is polled here.
    if (result != HAL_OK) return failController(Error);
    awaitingMailbox = true;
    return Ok;
}
}

void canbus_close(void)
{
    if (active) shutdown();
}

int canbus_open(int link, int role, uint32_t speed)
{
    if (link != Can || speed != 500000U || (role != Sender && role != Receiver))
        return Unsupported;
    int r = openController(CAN_MODE_NORMAL, role == Sender ? RequestId : ResponseId,
                           role == Sender ? ResponseId : RequestId);
    if (r == Ok) {
        memset(&stats, 0, sizeof stats);
        memset(&diag, 0, sizeof diag);
    }
    return r;
}

int canbus_send(const Packet *p)
{
    if (!active || !p || !p->size) return Error;
    if (p->size > sizeof outgoing.bytes) return Overflow;
    if (outgoing.size) return Busy;
    memcpy(outgoing.bytes, p->bytes, p->size);
    outgoing.size = p->size;
    queuedAt = board_us();
    ++label;
    fragmentIndex = 0;
    return Ok;
}

int canbus_poll(Packet *p)
{
    if (!active || !p) return Error;
    p->size = 0;
    uint32_t now = board_us();
    uint32_t esr = CAN1->ESR;
    if (esr & (CAN_ESR_LEC | CAN_ESR_BOFF)) {
        diag.last_esr = esr;
        if ((esr & CAN_ESR_LEC) == (3U << 4)) ++diag.ack_errors;
        CAN1->ESR = 0; // Clear sampled LEC; other ESR fields are read-only.
    }
    if (esr & CAN_ESR_BOFF) {
        ++diag.bus_off;
        return failController(Error);
    }
    if (CAN1->RF0R & CAN_RF0R_FOVR0) {
        ++diag.fifo_overruns;
        return failController(Overflow);
    }
    int result = serviceTx(now);
    if (result != Ok) return result;
    if (CanFragments::expire(assembly, now)) {
        ++stats.timeouts;
        return Timeout;
    }
    // FIFO depth is three. Read only observed entries; Receive(...,0) never waits.
    for (unsigned i = 0; i < 3 && __HAL_CAN_MSG_PENDING(&hcan1, CAN_FIFO0); ++i) {
        if (HAL_CAN_Receive(&hcan1, CAN_FIFO0, 0) != HAL_OK)
            return failController(Error);
        if (rx.IDE != CAN_ID_STD || rx.RTR != CAN_RTR_DATA || rx.StdId != rxId) {
            CanFragments::reset(assembly);
            ++stats.errors;
            return Error;
        }
        result = CanFragments::accept(assembly, rx.Data, rx.DLC, now, *p);
        if (result == Ok) ++stats.rx;
        else if (result != Empty) ++stats.errors;
        if (result != Empty) return result;
    }
    return Empty;
}

int canbus_busy(void) { return outgoing.size != 0; }
void canbus_stats(LinkStats *s) { if (s) *s = stats; }
void canbus_diagnostics(CanDiagnostics *out) { if (out) *out = diag; }
void canbus_reset_rx(void)
{
    CanFragments::reset(assembly);
    // Drop frames already queued at the old session boundary. The receiver
    // still requires a start marker for any later application object.
    if (active) {
        unsigned count = __HAL_CAN_MSG_PENDING(&hcan1, CAN_FIFO0);
        for (unsigned i = 0; i < count; ++i)
            HAL_CAN_Receive(&hcan1, CAN_FIFO0, 0);
    }
}

int canbus_loopback(void)
{
    int result = openController(CAN_MODE_SILENT_LOOPBACK, RequestId, RequestId);
    if (result != Ok) return result;
    // Explicit, single-frame diagnostic using blocking HAL with finite timeout.
    const uint8_t sample[] = {0x31, 0xc0, 0x00, 0x5a, 0xff};
    tx.DLC = sizeof sample;
    memcpy(tx.Data, sample, sizeof sample);
    HAL_StatusTypeDef hr = HAL_CAN_Transmit(&hcan1, 4);
    if (hr == HAL_OK) hr = HAL_CAN_Receive(&hcan1, CAN_FIFO0, 4);
    result = hr == HAL_TIMEOUT ? Timeout : Error;
    if (hr == HAL_OK && rx.StdId == RequestId && rx.IDE == CAN_ID_STD &&
        rx.RTR == CAN_RTR_DATA && rx.DLC == sizeof sample &&
        memcmp(sample, rx.Data, sizeof sample) == 0) result = Ok;
    shutdown();
    return result;
}
