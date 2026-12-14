#include "app_control.h"
#include "Protocol/protocol.h"
#include "Serial/serial_io.h"
#include <string.h>

extern "C" void board_led(int green, int on);
extern "C" void board_mark(unsigned number, int on);

namespace {
struct Driver {
    int (*open)(int,int,uint32_t);
    void (*close)();
    int (*send)(const Packet *);
    int (*poll)(Packet *);
    int (*busy)();
    void (*stats)(LinkStats *);
};
const Driver serial = {serial_open,serial_close,serial_send,serial_poll,serial_busy,serial_stats};
const Driver sync = {syncbus_open,syncbus_close,syncbus_send,syncbus_poll,syncbus_busy,syncbus_stats};
const Driver can = {canbus_open,canbus_close,canbus_send,canbus_poll,canbus_busy,canbus_stats};
const uint32_t handshakeRetryUs = 250000, queueDeadlineUs = 100000;
const Driver *driver;
Protocol protocol;
int role, link, lastLink, profile;
uint32_t speed, accepted, rejected, errors, localTimeouts;
uint32_t baselineReject,baselineErrors,baselineTimeouts;
bool raw,echo,measuring,runTracked,hasRunDelta;
LinkStats baseline,lastStats,runBegin,runDelta;
Packet queued;
uint32_t queuedAt,lastHandshake;
bool queuedBenchmark;
uint32_t bootTime,errorTime,activityTime;
bool errorPulse,activityPulse;
bool manual[2],manualValue[2];

const Driver *forLink(int value)
{
    if (value==Uart || value==Rs485) return &serial;
    if (value==Spi1 || value==Spi2 || value==I2c) return &sync;
    return value==Can ? &can : 0;
}
uint32_t defaultSpeed(int value)
{
    if (value==Uart || value==Rs485) return 115200;
    if (value==Spi1 || value==Spi2) return 1312500;
    if (value==I2c) return 100000;
    return value==Can ? 500000 : 0;
}
bool pendingIO()
{
    return queued.size || (driver && driver->busy());
}
bool occupied()
{
    return pendingIO() || protocol.waiting() || protocol.handshaking() || benchmark_running();
}
LinkStats subtract(const LinkStats &now,const LinkStats &start)
{
    LinkStats result = {now.tx-start.tx,now.rx-start.rx,now.errors-start.errors,
        now.timeouts-start.timeouts,now.frames-start.frames,now.bytes-start.bytes};
    return result;
}
void saveRun()
{
    if (runTracked && !benchmark_running()) {
        LinkStats current;
        driver->stats(&current);
        runDelta=subtract(current,runBegin);
        runTracked=false;
        hasRunDelta=true;
    }
}
void endMeasurement()
{
    if (measuring) board_mark(3,0);
    measuring=false;
}
void cancelTransaction()
{
    queued.size=0;
    queuedBenchmark=false;
    protocol.cancel_request();
    endMeasurement();
}
void signalError()
{
    errorTime=board_us();
    errorPulse=true;
}
void stopLink()
{
    saveRun();
    cancelTransaction();
    protocol.close();
    if (driver) {
        app_stats(lastStats);
        lastLink=link;
        driver->close();
    }
    driver=0;
    link=NoLink;
    speed=0;
    raw=echo=false;
    memset(&baseline,0,sizeof(baseline));
}
int selectLink(int value,uint32_t rate)
{
    stopLink();
    if (value==NoLink) return Ok;
    const Driver *next=forLink(value);
    if (!next) return Unsupported;
    int result=next->open(value,role,rate);
    if (result!=Ok) { ++errors; signalError(); return result; }
    driver=next;
    link=value;
    speed=rate;
    protocol.configure(role,profile);
    return Ok;
}
void queue(const Packet &p,bool isBenchmark)
{
    queued=p;
    queuedAt=board_us();
    queuedBenchmark=isBenchmark;
}
void finishAttempt(int outcome)
{
    benchmark_finish(outcome,board_us());
    saveRun();
    cancelTransaction();
}
void transferFault(int status)
{
    if (status==Timeout) ++localTimeouts;
    else ++errors;
    signalError();
    if (benchmark_running()) finishAttempt(status==Timeout ? BM_TIMEOUT : BM_ERROR);
    else cancelTransaction();
    // Serial framing regains synchronization on the next delimiter. A failed
    // synchronous exchange or CAN mailbox needs a fresh driver/session.
    if (driver!=&serial) {
        benchmark_stop();
        saveRun();
        stopLink();
    }
}
void flushQueue()
{
    if (!queued.size || !driver) return;
    if (board_us()-queuedAt>=queueDeadlineUs) { transferFault(Timeout); return; }
    int result=driver->send(&queued);
    if (result==Busy) return;
    if (result!=Ok) { transferFault(result); return; }
    if (queuedBenchmark) benchmark_sent(board_us(),queued.size);
    queued.size=0;
    queuedBenchmark=false;
}
void showRaw(const Packet &in)
{
    static const char digits[]="0123456789ABCDEF";
    char line[2*sizeof(in.bytes)+6]="RX ";
    unsigned pos=3;
    for (unsigned i=0;i<in.size;++i) {
        line[pos++]=digits[in.bytes[i]>>4];
        line[pos++]=digits[in.bytes[i]&15];
    }
    line[pos++]='\r'; line[pos++]='\n'; line[pos]=0;
    console_write(line);
}
void onPacket(const Packet &in)
{
    if (in.size==0 || in.size>sizeof(in.bytes)) { transferFault(Overflow); return; }
    activityTime=board_us(); activityPulse=true;
    if (raw || role==Test) {
        showRaw(in);
        if (echo && role==Receiver && !queued.size) queue(in,false);
        return;
    }
    if (profile==Unselected || queued.size) {
        ++rejected; benchmark_reject_observed(); signalError(); return;
    }
    const bool awaiting=protocol.waiting();
    const uint32_t previousHandlers=protocol.handlers();
    Packet response;
    board_mark(2,1);
    uint32_t start=benchmark_cycles();
    int result=protocol.receive(in,response);
    uint32_t elapsed=benchmark_cycles()-start;
    board_mark(2,0);
    if (awaiting && benchmark_running()) benchmark_crypto_verify(elapsed);
    if (result!=Ok) {
        ++rejected;
        benchmark_reject_observed();
        signalError();
        // Keep waiting for the authentic response until its own deadline.
        return;
    }
    // A CAN handshake reaches this point only after its complete object has
    // left the sole assembler. Later FIFO entries belong to later objects.
    if (role==Receiver && protocol.handlers()!=previousHandlers) ++accepted;
    if (response.size) {
        queue(response,false);
        lastHandshake=board_us();
    }
    if (awaiting && !protocol.waiting()) {
        ++accepted;
        if (benchmark_running()) {
            int outcome=benchmark_expired(board_us()) ? BM_TIMEOUT : BM_ACCEPT;
            finishAttempt(outcome);
        } else endMeasurement();
    }
}
int request(unsigned channel,unsigned level,bool inSeries)
{
    if (!driver || role!=Sender || raw || channel!=0 || level>100) return Error;
    if (queued.size || driver->busy() || protocol.waiting() || protocol.handshaking()) return Busy;
    Packet p;
    board_mark(3,1); measuring=true;
    board_mark(1,1);
    uint32_t start=benchmark_cycles();
    int result=protocol.request((uint8_t)channel,(uint8_t)level,p);
    uint32_t elapsed=benchmark_cycles()-start;
    board_mark(1,0);
    if (result!=Ok) { endMeasurement(); return result; }
    if (inSeries) benchmark_crypto(elapsed);
    queue(p,inSeries);
    return Ok;
}
void indicators()
{
    static bool booted;
    uint32_t now=board_us();
    if (now-bootTime>=150000u) booted=true;
    if (errorPulse && now-errorTime>=150000u) errorPulse=false;
    if (activityPulse && now-activityTime>=30000u) activityPulse=false;
    board_led(0,manual[0] ? manualValue[0] : (!booted || errorPulse));
    board_led(1,manual[1] ? manualValue[1] : (!booted || !activityPulse));
}
}

void app_status(AppStatus &out)
{
    out.role=role; out.link=link; out.last_link=lastLink; out.profile=profile; out.raw=raw; out.echo=echo;
    out.active=protocol.active(); out.handshaking=protocol.handshaking();
    out.waiting=protocol.waiting(); out.busy=occupied(); out.speed=speed;
    out.accepted=accepted; out.last_response_id=protocol.last_response_id();
    out.handlers=protocol.handlers(); out.level=protocol.level();
    out.timeouts=localTimeouts+protocol.timeouts()-baselineTimeouts;
    out.errors=errors-baselineErrors; out.rejected=rejected-baselineReject;
    out.inactivity_timeout_s=protocol.inactivity_timeout_seconds();
    out.session_idle_s=protocol.inactivity_seconds();
}
void app_stats(LinkStats &out)
{
    if (!driver) { out=lastStats; return; }
    LinkStats current;
    driver->stats(&current);
    out=subtract(current,baseline);
}
int app_clear_stats()
{
    if (occupied()) return Busy;
    if (driver) driver->stats(&baseline);
    memset(&lastStats,0,sizeof(lastStats));
    accepted=0;
    baselineReject=rejected; baselineErrors=errors;
    baselineTimeouts=localTimeouts+protocol.timeouts();
    return Ok;
}
int app_role(int value)
{
    if (value<Idle || value>Test) return Unsupported;
    if (occupied()) return Busy;
    stopLink();
    role=value; profile=Unselected;
    return Ok;
}
int app_link(int value)
{
    if (value<NoLink || value>Can || (role==Idle && value!=NoLink)) return Unsupported;
    if (occupied()) return Busy;
    return selectLink(value,defaultSpeed(value));
}
int app_speed(uint32_t value)
{
    if (!driver || !value) return Unsupported;
    if (occupied()) return Busy;
    return selectLink(link,value);
}
int app_profile_with_timeout(int value,uint32_t timeout_seconds)
{
    if (value<Base || value>Ascon || role==Idle || role==Test) return Unsupported;
#ifdef DIPLOM_BASE_ONLY
    if (value!=Base) return Unsupported;
#endif
#ifdef DIPLOM_NO_ASCON
    if (value==Ascon) return Unsupported;
#endif
#ifdef DIPLOM_ASCON_ONLY
    if (value==Hmac) return Unsupported;
#endif
    if (occupied()) return Busy;
    const uint32_t previous_timeout=protocol.inactivity_timeout_seconds();
    if (timeout_seconds && (value==Base || !protocol.set_inactivity_timeout(timeout_seconds)))
        return Error;
    profile=value;
    // Reopen to flush pending transport bytes from the previous profile.
    int result=selectLink(link,speed);
    if (result!=Ok && timeout_seconds) protocol.set_inactivity_timeout(previous_timeout);
    return result;
}
int app_profile(int value)
{
    return app_profile_with_timeout(value,0);
}
int app_session_timeout(uint32_t timeout_seconds)
{
    if (role==Idle || role==Test || profile==Unselected || profile==Base) return Unsupported;
    if (benchmark_running()) return Busy;
    // Apply the old deadline first: changing it must never revive an expired session.
    protocol.tick();
    if (!protocol.active() || protocol.handshaking() || protocol.waiting()) return Error;
    return protocol.set_inactivity_timeout(timeout_seconds) ? Ok : Error;
}
int app_session_close()
{
    if (pendingIO() || benchmark_running()) return Busy;
    int result=selectLink(link,speed);
    protocol.close();
    return result;
}
int app_session_new()
{
    if (!driver || role!=Sender || profile==Unselected || raw) return Unsupported;
    if (occupied()) return Busy;
    Packet hello;
    int result=protocol.start(hello);
    if (result==Ok && hello.size) {
        queue(hello,false);
        lastHandshake=board_us();
    }
    return result;
}
int app_level(unsigned channel,unsigned value)
{
    return benchmark_running() ? Busy : request(channel,value,false);
}
int app_raw_mode(bool on)
{
    if (!driver || role==Idle) return Unsupported;
    if (occupied()) return Busy;
    if (raw==on) return Ok;
    if (on && protocol.active()) return Busy;
    // Reset transport state so bytes admitted under one framing mode cannot
    // be merged with bytes from another. Raw is an explicit CLI operation.
    int result=selectLink(link,speed);
    if (result!=Ok) return result;
    if (driver==&serial) {
        result=serial_set_raw(on);
        if (result!=Ok) { stopLink(); return result; }
    }
    raw=on;
    if (on) protocol.close();
    return Ok;
}
int app_raw_send(const Packet &p)
{
    if (!driver || role==Test || !p.size || p.size>sizeof(p.bytes)) return Error;
    int result=app_raw_mode(true);
    if (result!=Ok) return result;
    queue(p,false);
    return Ok;
}
int app_echo(bool on)
{
    if (!driver || role!=Receiver) return Unsupported;
    if (pendingIO()) return Busy;
    if (on) {
        int result=app_raw_mode(true);
        if (result!=Ok) return result;
    }
    echo=on;
    return Ok;
}
int app_test_start()
{
    if (!driver || role!=Sender || raw || !protocol.active()) return Error;
    if (occupied()) return Busy;
    int result=benchmark_start(role,link,profile,speed,board_us());
    if (result==Ok) {
        driver->stats(&runBegin);
        runTracked=true;
        hasRunDelta=false;
    }
    return result;
}
int app_test_stop()
{
    if (!benchmark_running()) return Error;
    benchmark_stop();
    saveRun();
    cancelTransaction();
    return Ok;
}
void app_export_csv(BenchmarkEmit emit)
{
    benchmark_csv(emit,hasRunDelta ? &runDelta : 0);
}
void app_led(bool green,bool on)
{
    unsigned i=green ? 1u : 0u;
    manual[i]=true;
    manualValue[i]=on;
    board_led((int)i,on);
}
void App_Init(void)
{
    benchmark_reset();
    benchmark_clock_init();
    console_init();
    bootTime=board_us();
    indicators();
    console_write("Diplom_F405 0.2.0-rc.2 ready; type help\r\n");
}
void App_Update(void)
{
    // Reject expired operations before reading any new response.
    if (benchmark_expired(board_us())) finishAttempt(BM_TIMEOUT);
    bool wasWaiting=protocol.waiting();
    protocol.tick();
    if (wasWaiting && !protocol.waiting()) {
        if (benchmark_running()) finishAttempt(BM_TIMEOUT);
        else cancelTransaction();
        signalError();
    }
    flushQueue();
    if (driver) {
        Packet in;
        int result=driver->poll(&in);
        if (result==Ok) onPacket(in);
        else if (result!=Empty && result!=Busy) transferFault(result);
    }
    if (driver && role==Sender && protocol.handshaking() && !pendingIO() &&
        board_us()-lastHandshake>=handshakeRetryUs) {
        Packet retry;
        if (protocol.retry(retry)==Ok) queue(retry,false);
        lastHandshake=board_us();
    }
    if (benchmark_due(board_us())) {
        int result=request(0,50,true);
        if (result!=Ok) finishAttempt(BM_ERROR);
    }
    flushQueue();
    indicators();
    console_poll();
    cli_poll();
}
