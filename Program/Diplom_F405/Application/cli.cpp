#include "app_control.h"
#include "Protocol/protocol.h"
#include "cli_parse.h"
#include "Serial/serial_io.h"
#include "Can/can_diag.h"
#ifndef DIPLOM_BASE_ONLY
#include "Crypto/crypto.h"
#endif

extern "C" uint32_t board_ms(void);
extern "C" void board_reboot(void);

namespace {
const char *const roles[] = {"idle","sender","receiver","test"};
const char *const links[] = {"none","uart","rs485","spi1","spi2","i2c","can"};
const char *const profiles[] = {"unselected","base","hmac","ascon"};
const char *const results[] = {"OK","ERR busy","ERR timeout","ERR input or state",
                               "ERR overflow","ERR unsupported","ERR empty"};
LineReader reader;

bool eq(const char *a, const char *b) { return strcmp(a,b)==0; }
template<unsigned N>
int lookup(const char *word, const char *const (&names)[N]) {
    for (unsigned i=0;i<N;++i) if(eq(word,names[i])) return (int)i;
    return -1;
}
void line(const char *s) { console_write(s); console_write("\r\n"); }
void reply(int status) {
    line(status>=Ok && status<=Empty ? results[status] : "ERR internal");
}
void field(const char *label, uint32_t value) {
    char text[11];
    char *start=text+10;
    *start='\0';
    do { *--start=(char)('0'+value%10U); value/=10U; } while(value);
    console_write(label);
    console_write(start);
}
void status(const AppStatus &state) {
    console_write("role="); console_write(roles[state.role]);
    console_write(" interface="); console_write(links[state.link]);
    console_write(" security="); console_write(profiles[state.profile]);
    field(" speed=",state.speed); field(" session_active=",state.active);
    field(" handshaking=",state.handshaking); field(" pending=",state.waiting);
    field(" busy=",state.busy); field(" raw=",state.raw); field(" echo=",state.echo);
    field(" level=",state.level); field(" handler_count=",state.handlers);
    field(" accepted=",state.accepted); field(" last_response_id=",state.last_response_id); line("");
}
void stats(const AppStatus &state) {
    LinkStats s;
    uint32_t rx_loss,tx_loss;
    app_stats(s);
    console_losses(&rx_loss,&tx_loss);
    int source=state.link==NoLink ? state.last_link : state.link;
    console_write("stats_interface="); console_write(links[source]);
    field(" tx=",s.tx); field(" rx=",s.rx); field(" frames=",s.frames);
    field(" transport_bytes=",s.bytes); field(" link_errors=",s.errors);
    field(" link_timeouts=",s.timeouts); field(" timeouts=",state.timeouts);
    field(" rejected=",state.rejected); field(" errors=",state.errors);
    field(" handler_count=",state.handlers); field(" cli_rx_loss=",rx_loss);
    field(" cli_tx_loss=",tx_loss); line("");
    if (source==Can) {
        CanDiagnostics d;
        canbus_diagnostics(&d);
        field("bus_off=",d.bus_off); field(" ack_errors_observed=",d.ack_errors);
        field(" fifo_overruns=",d.fifo_overruns); field(" last_esr=",d.last_esr); line("");
    }
}
void monitor_status() {
    MonitorStats m;
    serial_monitor_stats(&m);
    field("monitor_active=",m.running); field(" cobs=",m.cobs);
    field(" started_us=",m.started_us); field(" stopped_us=",m.stopped_us);
    field(" bytes=",m.bytes); field(" cobs_frames=",m.frames);
    field(" framing_errors=",m.framing_errors); field(" uart_errors=",m.uart_errors);
    field(" overruns=",m.overruns); field(" stored=",m.stored);
    field(" capture_dropped=",m.dropped); line("");
}
void monitor_export() {
    MonitorStats m;
    serial_monitor_stats(&m);
    // One foreground writer. Reserve space for the whole report before enqueuing it.
    if (m.running || console_tx_space()<32U+19U*m.stored) { reply(Busy); return; }
    static const char digits[]="0123456789ABCDEF";
    line("index,timestamp_us,byte_hex");
    for (unsigned i=0;i<m.stored;++i) {
        uint32_t timestamp;
        uint8_t byte;
        if (serial_monitor_sample(i,&timestamp,&byte)!=Ok) { reply(Error); return; }
        char hex[]={digits[byte>>4],digits[byte&15],0};
        field("",i); field(",",timestamp); console_write(","); line(hex);
    }
}
void monitor_summary() {
    MonitorStats m;
    serial_monitor_stats(&m);
    if (m.running || console_tx_space()<256U) { reply(Busy); return; }
    line("cobs,started_us,stopped_us,bytes,cobs_frames,framing_errors,uart_errors,overruns,stored,capture_dropped");
    field("",m.cobs); field(",",m.started_us); field(",",m.stopped_us);
    field(",",m.bytes); field(",",m.frames); field(",",m.framing_errors);
    field(",",m.uart_errors); field(",",m.overruns); field(",",m.stored);
    field(",",m.dropped); line("");
}
int nibble(char ch) {
    if (ch>='0' && ch<='9') return ch-'0';
    if (ch>='a' && ch<='f') return ch-'a'+10;
    if (ch>='A' && ch<='F') return ch-'A'+10;
    return -1;
}
bool parse_packet(const char *text, Packet &packet) {
    size_t count=strlen(text);
    if (!count || count%2 || count/2>sizeof(packet.bytes)) return false;
    packet.size=(uint16_t)(count/2);
    for (size_t i=0;i<packet.size;++i) {
        int upper=nibble(text[2*i]), lower=nibble(text[2*i+1]);
        if (upper<0 || lower<0) return false;
        packet.bytes[i]=(uint8_t)((upper<<4)|lower);
    }
    return true;
}
void help() {
    line("help | version | info | status | uptime | reboot");
    line("role idle|sender|receiver|test | interface none|uart|rs485|spi1|spi2|i2c|can");
    console_write("security base");
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_ASCON_ONLY)
    console_write("|hmac");
#endif
#if !defined(DIPLOM_BASE_ONLY) && !defined(DIPLOM_NO_ASCON)
    console_write("|ascon");
#endif
    line(" | speed <bits/s> | session new|status|close");
    line("led red|green on|off | raw mode|echo on|off | raw send <hex>");
    line("set_level 0 <0..100> | stats [clear] | export csv");
    line("role monitor (UART RX) | monitor start raw|cobs | monitor stop|status|clear");
    line("monitor export|summary | test count <1..1000000> | test start|stop|status");
#ifdef DIPLOM_BASE_ONLY
    line("selftest [all|timer|protocol|can-loopback]");
#else
    line("selftest [all|timer|crypto|protocol|can-loopback]");
#endif
}
void selftest(const char *which,const AppStatus &state) {
    bool all=eq(which,"all");
    if (state.busy || state.waiting || state.handshaking || benchmark_running()) {
        reply(Busy); return;
    }
    if (eq(which,"protocol")) {
        if (state.link!=NoLink) { line("ERR select interface none"); return; }
        if (state.profile==Unselected) { line("ERR select role and security profile"); return; }
        reply(protocol_selftest(state.profile)); return;
    }
    if (eq(which,"can-loopback")) {
        reply((state.link==NoLink && state.role==Idle)?canbus_loopback():Busy); return;
    }
    if (!all && !eq(which,"timer") && !eq(which,"crypto")) { reply(Unsupported); return; }
    if (all || eq(which,"timer")) {
        uint32_t start=board_us();
        bool moved=false;
        for (unsigned i=0;i<256 && !moved;++i) moved=board_us()!=start;
        line(moved?"timer TIM2 counting":"ERR TIM2 stalled");
        field("dwt_available=",benchmark_clock_available());
        if (benchmark_clock_available()) field(" read_overhead_cycles=",benchmark_clock_overhead());
        line("");
    }
#ifndef DIPLOM_BASE_ONLY
    if (all || eq(which,"crypto")) line(crypto_selftest()?"crypto KAT PASS":"ERR crypto KAT");
#else
    if (eq(which,"crypto")) reply(Unsupported);
#endif
}
void execute(int argc, char **argv) {
    const char *cmd=argv[0];
    const char *a=argc>1?argv[1]:"";
    const char *b=argc>2?argv[2]:"";
    AppStatus state;
    app_status(state);
    uint32_t n=0, m=0;
    int index;
    if (argc==1 && eq(cmd,"help")) { help(); return; }
    if (argc==1 && eq(cmd,"version")) { line("Diplom_F405 v0.2.0-rc.2"); return; }
    if (argc==1 && eq(cmd,"info")) {
        line("STM32F405RGT6 HAL 1.3.1 Keil4 design HSE 8MHz SYSCLK 168MHz USART6 115200 8N1");
        return;
    }
    if ((argc==1 && eq(cmd,"status")) || (argc==2 && eq(cmd,"session") && eq(a,"status"))) {
        status(state); return;
    }
    if (argc==1 && eq(cmd,"uptime")) { field("uptime_ms=",board_ms()); line(""); return; }
    if (argc==1 && eq(cmd,"reboot")) { board_reboot(); return; }
    if (argc==1 && eq(cmd,"stats")) { stats(state); return; }
    if (argc==2 && eq(cmd,"stats") && eq(a,"clear")) { reply(app_clear_stats()); return; }
    if (argc<=2 && eq(cmd,"selftest")) { selftest(argc==1?"all":a,state); return; }
    if (argc==3 && eq(cmd,"led") && (eq(a,"red") || eq(a,"green")) && (eq(b,"on") || eq(b,"off"))) {
        app_led(eq(a,"green"),eq(b,"on")); reply(Ok); return;
    }
    if (argc==2 && eq(cmd,"role") && eq(a,"monitor")) { reply(app_role(Test)); return; }
    if (argc==3 && eq(cmd,"monitor") && eq(a,"start") && (eq(b,"raw") || eq(b,"cobs"))) {
        reply(serial_monitor_start(eq(b,"cobs"))); return;
    }
    if (argc==2 && eq(cmd,"monitor")) {
        if (eq(a,"stop")) { reply(serial_monitor_stop()); return; }
        if (eq(a,"clear")) { reply(serial_monitor_clear()); return; }
        if (eq(a,"status")) { monitor_status(); return; }
        if (eq(a,"export")) { monitor_export(); return; }
        if (eq(a,"summary")) { monitor_summary(); return; }
    }
    if (argc==2 && eq(cmd,"role") && (index=lookup(a,roles))>=0) { reply(app_role(index)); return; }
    if (argc==2 && eq(cmd,"interface") && (index=lookup(a,links))>=0) { reply(app_link(index)); return; }
    if (argc==2 && eq(cmd,"security") && (index=lookup(a,profiles))>0) { reply(app_profile(index)); return; }
    if (argc==2 && eq(cmd,"speed") && number(a,0xFFFFFFFFUL,n)) { reply(app_speed(n)); return; }
    if (argc==2 && eq(cmd,"session") && eq(a,"new")) { reply(app_session_new()); return; }
    if (argc==2 && eq(cmd,"session") && eq(a,"close")) { reply(app_session_close()); return; }
    if (argc==3 && eq(cmd,"raw")) {
        if(eq(a,"send")) {
            Packet p;
            reply(parse_packet(b,p)?app_raw_send(p):Error); return;
        }
        if(eq(b,"on") || eq(b,"off")) {
            if(eq(a,"mode")) {reply(app_raw_mode(eq(b,"on"))); return;}
            if(eq(a,"echo")) {reply(app_echo(eq(b,"on"))); return;}
        }
    }
    if (argc==3 && eq(cmd,"set_level") && number(a,0,n) && number(b,100,m)) {
        reply(app_level(n,m)); return;
    }
    if (argc==3 && eq(cmd,"test") && eq(a,"count") && number(b,1000000,n)) {
        reply(benchmark_count(n)); return;
    }
    if (argc==2 && eq(cmd,"test") && eq(a,"start")) { reply(app_test_start()); return; }
    if (argc==2 && eq(cmd,"test") && eq(a,"stop")) { reply(app_test_stop()); return; }
    if (argc==2 && eq(cmd,"test") && eq(a,"status")) { benchmark_status(console_write); return; }
    if (argc==2 && eq(cmd,"export") && eq(a,"csv")) {
        if(benchmark_running()) reply(Busy); else app_export_csv(console_write);
        return;
    }
    line("ERR command or arguments; use help");
}
}

void cli_poll() {
    for (unsigned i=0;i<32;++i) {
        int ch=console_get();
        if (ch==-1) break;
        int line_status=reader.put(ch);
        if (line_status<0) { line("ERR line lost or too long"); return; }
        if (line_status>0) {
            char *argv[3];
            int argc=split_args(reader.data(),argv,3);
            if (argc<0) line("ERR too many arguments");
            else if(argc) execute(argc,argv);
            return;
        }
    }
}
