#include "serial_io.h"
#include "framing.h"
#include "usart.h"
#include <string.h>

namespace {
struct IrqGuard {
    uint32_t mask;
    IrqGuard() : mask(__get_PRIMASK()) { __disable_irq(); __DMB(); }
    ~IrqGuard() { __DMB(); __set_PRIMASK(mask); }
private:
    IrqGuard(const IrqGuard&);
    IrqGuard& operator=(const IrqGuard&);
};

struct Input {
    framing::Ring<256> ring;
    volatile bool lost;
    volatile uint32_t errors;
};
Input diag_rx, link_rx;
framing::Ring<2048> diag_tx;
uint32_t diag_tx_drops;
bool diag_on;

UART_HandleTypeDef *active;
int current_role;
bool raw, discard;
volatile bool sending;
uint8_t wire[framing::MaxWire], encoded[framing::MaxEncoded];
volatile unsigned tx_pos, tx_len;
unsigned partial;
uint32_t started_us, rx_started_us, limit_us;
LinkStats totals;

const uint32_t receive_errors = USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE;
MonitorStats monitor;
volatile bool monitoring;
volatile bool monitor_selected;
uint32_t monitor_times[MonitorCapacity];
uint8_t monitor_bytes[MonitorCapacity];
unsigned monitor_length, monitor_remaining;
bool monitor_resync;

void monitor_receive(USART_TypeDef *u, uint32_t sr) {
    if (!(sr & (USART_SR_RXNE | receive_errors))) return;
    const uint32_t timestamp = board_us();
    const uint8_t byte = static_cast<uint8_t>(u->DR);
    if (sr & receive_errors) {
        ++monitor.uart_errors;
        if (sr & USART_SR_ORE) ++monitor.overruns;
        monitor_resync = true;
        monitor_length = monitor_remaining = 0;
        return;
    }

    ++monitor.bytes;
    if (monitor.stored < MonitorCapacity) {
        unsigned i = monitor.stored++;
        monitor_times[i] = timestamp;
        monitor_bytes[i] = byte;
    } else {
        ++monitor.dropped;
    }

    if (!monitor.cobs) return;
    if (!byte) {
        if (!monitor_resync && monitor_length) {
            if (monitor_length >= 2 && !monitor_remaining) ++monitor.frames;
            else ++monitor.framing_errors;
        }
        monitor_resync = false;
        monitor_length = monitor_remaining = 0;
        return;
    }
    if (monitor_resync) return;
    if (++monitor_length > framing::MaxEncoded) {
        ++monitor.framing_errors;
        monitor_resync = true;
        return;
    }
    if (monitor_remaining) --monitor_remaining;
    else monitor_remaining = byte - 1U;
}

void direction(bool tx) {
    if (active == &huart3)
        HAL_GPIO_WritePin(RS485_DIR_GPIO_Port,RS485_DIR_Pin,
                          tx ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void reset_rx(Input &input) {
    input.ring.clear();
    input.lost = false;
}

bool configure(UART_HandleTypeDef &h, USART_TypeDef *u, uint32_t speed, bool passive) {
    h.Instance = u;
    h.Init.BaudRate = speed;
    h.Init.WordLength = UART_WORDLENGTH_8B;
    h.Init.StopBits = UART_STOPBITS_1;
    h.Init.Parity = UART_PARITY_NONE;
    h.Init.Mode = passive ? UART_MODE_RX : UART_MODE_TX_RX;
    h.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    h.Init.OverSampling = UART_OVERSAMPLING_16;
    return HAL_UART_Init(&h) == HAL_OK;
}

void receive(USART_TypeDef *u, uint32_t sr, Input &input) {
    if (!(sr & (USART_SR_RXNE | receive_errors))) return;
    // The F405 clears RXNE/errors on the SR, DR read sequence.
    const uint8_t byte = static_cast<uint8_t>(u->DR);
    if ((sr & receive_errors) || !input.ring.push(byte)) {
        ++input.errors;
        input.lost = true;
    }
}

int next_byte(Input &in) {
    IrqGuard guard;
    if (in.lost) {
        reset_rx(in);
        return -2;
    }
    return in.ring.pop();
}

void end_tx() {
    active->Instance->CR1 &= ~(USART_CR1_TXEIE | USART_CR1_TCIE);
    direction(false);
    sending = false;
}
}

void serial_irq(unsigned port) {
    if (port == 6) {
        if (!diag_on) return;
        const uint32_t sr = USART6->SR;
        receive(USART6,sr,diag_rx);
        if ((sr & USART_SR_TXE) && (USART6->CR1 & USART_CR1_TXEIE)) {
            int v = diag_tx.pop();
            if (v >= 0) USART6->DR = static_cast<uint32_t>(v);
            else USART6->CR1 &= ~USART_CR1_TXEIE;
        }
        return;
    }
    if (!active || (active == &huart2 ? port != 2 : port != 3)) return;
    USART_TypeDef *u = active->Instance;
    const uint32_t sr = u->SR;
    if (monitor_selected) {
        if (monitoring) monitor_receive(u,sr);
        else if (sr & (USART_SR_RXNE | receive_errors)) (void)u->DR;
        return;
    }
    receive(u,sr,link_rx);
    if (!sending) return;
    if ((sr & USART_SR_TXE) && (u->CR1 & USART_CR1_TXEIE)) {
        u->DR = wire[tx_pos++];
        if (tx_pos == tx_len)
            u->CR1 = (u->CR1 & ~USART_CR1_TXEIE) | USART_CR1_TCIE;
    } else if ((sr & USART_SR_TC) && (u->CR1 & USART_CR1_TCIE)) {
        // Only TC covers the final stop bit on the physical line.
        end_tx();
        ++totals.tx;
        ++totals.frames;
        totals.bytes += tx_len;
    }
}

void console_init(void) {
    if (diag_on) return;
    diag_on = configure(huart6, USART6, 115200, false);
    if (diag_on) USART6->CR1 |= USART_CR1_RXNEIE;
}

int console_get(void) { return next_byte(diag_rx); }

void console_write(const char *text) {
    if (!text || !diag_on) return;
    const size_t len = strlen(text);
    if (len > diag_tx.free_space()) { ++diag_tx_drops; return; }
    for (size_t i = 0; i < len; ++i) {
        IrqGuard guard;
        diag_tx.push(static_cast<uint8_t>(text[i]));
    }
    IrqGuard guard;
    USART6->CR1 |= USART_CR1_TXEIE;
}
void console_poll(void) { /* Transmission progresses in USART6 IRQ. */ }
void console_losses(uint32_t *rx_events, uint32_t *tx_messages) {
    IrqGuard guard;
    if (rx_events) *rx_events = diag_rx.errors;
    if (tx_messages) *tx_messages = diag_tx_drops;
}

int serial_open(int link, int role, uint32_t speed) {
    if (active) return Busy;
    if ((link != Uart && link != Rs485) ||
        (role != Sender && role != Receiver && role != Test)) return Unsupported;
    if (speed < 9600 || speed > 1000000) return Unsupported;
    active = link == Uart ? &huart2 : &huart3;
    current_role = role;
    monitor_selected = false;
    raw = discard = sending = false;
    partial = 0;
    memset(&totals,0,sizeof(totals));
    reset_rx(link_rx);
    link_rx.errors = 0;
    direction(false);
    if (!configure(*active,link == Uart ? USART2 : USART3,speed,role == Test)) {
        serial_close();
        return Error;
    }
    if (role == Test)
        HAL_GPIO_DeInit(link == Uart ? GPIOA : GPIOB,link == Uart ? GPIO_PIN_2 : GPIO_PIN_10);
    // Four frame times, plus 2 ms scheduler allowance; fits uint32_t at 9600.
    limit_us = 2000U + (40000000U / speed) * framing::MaxWire;
    active->Instance->CR1 |= USART_CR1_RXNEIE;
    return Ok;
}
void serial_close(void) {
    if (!active) return;
    {
        IrqGuard guard;
        active->Instance->CR1 &= ~USART_CR1_RXNEIE;
        if (monitoring) { monitor.stopped_us = board_us(); monitoring = false; }
        end_tx();
        reset_rx(link_rx);
    }
    HAL_UART_DeInit(active);
    active = 0;
    partial = 0;
    raw = discard = false;
}

int serial_set_raw(int enabled) {
    if (!active) return Unsupported;
    IrqGuard guard;
    if (sending || monitoring) return Busy;
    if (raw != (enabled != 0)) {
        raw = enabled != 0;
        partial = 0;
        discard = false;
        reset_rx(link_rx);
    }
    return Ok;
}

int serial_busy(void) { return active && (sending || monitoring); }

int serial_send(const Packet *p) {
    if (!active || current_role == Test) return Unsupported;
    if (!p || !p->size || p->size > sizeof(p->bytes)) return Error;
    if (sending) return Busy;
    if (raw) {
        memcpy(wire,p->bytes,p->size);
        tx_len = p->size;
    } else tx_len = framing::encode(*p,wire);
    started_us = board_us();
    IrqGuard guard;
    direction(true);
    tx_pos = 0;
    sending = true;
    active->Instance->CR1 |= USART_CR1_TXEIE;
    return Ok;
}

int serial_poll(Packet *p) {
    if (!active || !p) return Error;
    p->size = 0;
    if (monitoring) return Empty;
    if (sending && board_us() - started_us >= limit_us) {
        IrqGuard guard;
        if (sending) { end_tx(); ++totals.timeouts; return Timeout; }
    }
    if (partial && board_us() - rx_started_us >= limit_us) {
        partial = 0;
        discard = true;
        ++totals.timeouts;
        return Timeout;
    }
    for (unsigned budget = 0; budget < sizeof(p->bytes); ++budget) {
        const int v = next_byte(link_rx);
        if (v == -2) {
            partial = 0;
            discard = !raw;
            p->size = 0;
            if (sending && active == &huart3) {
                IrqGuard guard;
                end_tx();
            }
            return Overflow;
        }
        if (v < 0) break;
        if (raw) { p->bytes[p->size++] = static_cast<uint8_t>(v); continue; }
        if (!v) {
            if (discard || !partial) { discard = false; continue; }
            int result = framing::decode(encoded,partial,*p);
            partial = 0;
            if (result == Ok) ++totals.rx;
            else ++totals.errors;
            return result;
        }
        if (discard) continue;
        if (partial == sizeof(encoded)) {
            partial = 0;
            discard = true;
            ++totals.errors;
            return Overflow;
        }
        if (!partial) rx_started_us = board_us();
        encoded[partial++] = static_cast<uint8_t>(v);
    }
    if (p->size) { ++totals.rx; return Ok; }
    return Empty;
}

void serial_stats(LinkStats *s) {
    if (!s) return;
    IrqGuard guard;
    *s = totals;
    s->errors += link_rx.errors;
}

unsigned console_tx_space(void) {
    IrqGuard guard;
    return diag_tx.free_space();
}

int serial_monitor_start(int cobs) {
    IrqGuard guard;
    if (active != &huart2 || current_role != Test) return Unsupported;
    if (monitoring || sending) return Busy;
    memset(&monitor,0,sizeof(monitor));
    reset_rx(link_rx);
    partial = 0;
    discard = false;
    monitor_length = monitor_remaining = 0;
    monitor_resync = false;
    monitor.cobs = cobs != 0;
    monitor.started_us = board_us();
    monitor_selected = true;
    monitoring = true;
    return Ok;
}
int serial_monitor_stop(void) {
    IrqGuard guard;
    if (!monitoring) return Error;
    monitor.stopped_us = board_us();
    monitoring = false;
    return Ok;
}
int serial_monitor_clear(void) {
    IrqGuard guard;
    if (monitoring) return Busy;
    memset(&monitor,0,sizeof(monitor));
    return Ok;
}
void serial_monitor_stats(MonitorStats *stats) {
    IrqGuard guard;
    *stats = monitor;
    stats->running = monitoring;
}
int serial_monitor_sample(unsigned index, uint32_t *timestamp, uint8_t *byte) {
    if (monitoring) return Busy;
    if (index >= monitor.stored) return Empty;
    *timestamp = monitor_times[index];
    *byte = monitor_bytes[index];
    return Ok;
}
