#include "../../Application/app_control.h"
#include "../../Application/Protocol/protocol.h"
#include "../../Application/Serial/serial_io.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// The transport model returns one complete object per poll. Cryptography,
// establishment, admission, App timing/queueing and CSV use production code.
namespace {
uint32_t clockUs=100, randomStep=0;
Protocol peer;
Packet inbox,delayed;
LinkStats counts;
bool opened,dropOnce,corruptOnce,rawMode;
int refuseOnce, nextFault;
int boardMarks[5], ledState[2];
char csv[2000];
void append(const char *s)
{
    size_t n=strlen(csv),m=strlen(s);
    assert(n+m<sizeof(csv)); memcpy(csv+n,s,m+1);
}
int openLink(int,int,uint32_t)
{
    opened=true; inbox.size=delayed.size=0; rawMode=false;
    memset(&counts,0,sizeof counts);
    return Ok;
}
void closeLink(){ opened=false; inbox.size=delayed.size=0; }
int send(const Packet *p)
{
    assert(opened);
    if(refuseOnce){--refuseOnce;return Busy;}
    ++counts.tx; ++counts.frames; counts.bytes+=p->size;
    if(dropOnce){dropOnce=false;return Ok;}
    if(rawMode){inbox=*p;return Ok;}
    Packet out;
    assert(peer.receive(*p,out)==Ok && !inbox.size);
    inbox=out;
    if(corruptOnce && out.size){
        corruptOnce=false; delayed=out; inbox.bytes[inbox.size-1]^=1;
    }
    return Ok;
}
int poll(Packet *p)
{
    assert(opened);
    if(nextFault){int f=nextFault; nextFault=0;return f;}
    if(!inbox.size)return Empty;
    *p=inbox; inbox=delayed;delayed.size=0; ++counts.rx;
    return Ok;
}
void advance(uint32_t dt){clockUs+=dt;App_Update();}
AppStatus state(){AppStatus status;app_status(status);return status;}
}

uint32_t board_us(){return clockUs;}
int board_random(uint8_t out[16]){
    ++randomStep;
    for(unsigned i=0;i<16;++i)out[i]=(uint8_t)(randomStep+i);
    return Ok;
}
extern "C" void board_led(int green,int on){ledState[green]=on;}
extern "C" void board_mark(unsigned n,int on){assert(n>0 && n<=3);boardMarks[n]=on;}
void console_init(){} void console_poll(){} void console_write(const char*){}
void cli_poll(){}
void benchmark_clock_init(){}
int benchmark_clock_available(){return 1;}
uint32_t benchmark_clock_overhead(){return 1;}
uint32_t benchmark_cycles(){static uint32_t v; return ++v;}
int serial_set_raw(int enabled){rawMode=enabled!=0;return Ok;}
#define MODEL(prefix) \
int prefix##_open(int l,int r,uint32_t s){return openLink(l,r,s);} \
void prefix##_close(){closeLink();} \
int prefix##_send(const Packet *p){return send(p);} \
int prefix##_poll(Packet *p){return poll(p);} \
int prefix##_busy(){return 0;} \
void prefix##_stats(LinkStats *s){*s=counts;}
MODEL(serial)
MODEL(syncbus)
MODEL(canbus)

int main(){
    App_Init();
    assert(state().role==Idle && state().link==NoLink && !opened);
    assert(app_level(0,30)==Error && app_link(Uart)==Unsupported);
    assert(app_role(Sender)==Ok && app_link(Uart)==Ok);
    assert(!state().active && app_test_start()==Error);
    assert(app_profile(Hmac)==Ok);
    peer.configure(Receiver,Hmac);
    dropOnce=true;
    assert(app_session_new()==Ok);
    assert(app_role(Idle)==Busy);
    advance(10);
    assert(state().handshaking && !state().active);
    advance(250000);
    advance(10);advance(10);advance(10);
    assert(state().active && peer.active());
    assert(app_raw_mode(true)==Busy && !state().raw);
    refuseOnce=2;
    assert(app_level(0,41)==Ok);
    assert(app_link(NoLink)==Busy);
    for(unsigned i=0;i<5;++i)advance(10);
    assert(peer.handlers()==1 && peer.level()==41 && state().accepted==1);
    assert(!state().waiting && !boardMarks[3]);
    assert(benchmark_count(2)==Ok && app_test_start()==Ok);
    corruptOnce=true;
    advance(1);advance(10); advance(10);
    advance(50000); advance(10);
    assert(!benchmark_running() && peer.handlers()==3);
    assert(state().rejected==1 && state().accepted==3);
    app_export_csv(append);
    assert(strstr(csv,"sender,uart,115200,4,2,2,2,3,2,1,0,0,")!=0);
    // Expired request never receives benchmark credit, even for a valid late reply.
    assert(benchmark_count(1)==Ok && app_test_start()==Ok);
    advance(10); advance(20000);
    assert(!state().waiting && !benchmark_running());
    csv[0]=0; app_export_csv(append);
    assert(strstr(csv,"sender,uart,115200,4,1,1,1,0,0,0,1,0,")!=0);
    assert(app_session_close()==Ok && !state().active);
    Packet raw; raw.size=3;raw.bytes[0]=0;raw.bytes[1]=0x19;raw.bytes[2]=0;
    assert(app_raw_send(raw)==Ok);
    advance(10);advance(10);
    assert(state().raw && !state().active && app_echo(true)==Unsupported);
    assert(app_role(Idle)==Ok && !opened);
    assert(app_role(Sender)==Ok && app_link(Can)==Ok && app_profile(Base)==Ok);
    peer.configure(Receiver,Base);
    assert(app_session_new()==Ok && app_level(0,23)==Ok);
    advance(10);
    nextFault=Error;advance(10);
    assert(!opened && state().link==NoLink && state().last_link==Can);
    LinkStats last; app_stats(last);assert(last.tx==1);
    assert(app_clear_stats()==Ok);app_stats(last);assert(last.tx==0);
    app_led(false,true);advance(200000);assert(ledState[0]==1);
    puts("App: session retry, queued TX, measured HMAC exchange, deadline, raw and CAN fault passed");
}
