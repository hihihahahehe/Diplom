#include "internal.hpp"
namespace sync_io {
LinkStats counts;
const uint32_t transfer_limit_us=100000;
}
using namespace sync_io;
static int selected=NoLink;
static bool passive=false;
int syncbus_open(int link,int role,uint32_t speed) {
    if(selected!=NoLink) return Busy;
    if((link!=Spi1 && link!=Spi2 && link!=I2c) ||
       (role!=Sender && role!=Receiver && role!=Test)) return Unsupported;
    memset(&counts,0,sizeof counts);
    int rc=Ok;
    passive=(role==Test);
    if(!passive) rc=(link==I2c)?i2c_open(role,speed):spi_open(link,role,speed);
    if(rc==Ok) selected=link;
    return rc;
}
void syncbus_close() {
    if(selected!=NoLink && !passive) {
        if(selected==I2c) i2c_close(); else spi_close();
    }
    selected=NoLink;
    passive=false;
}
int syncbus_send(const Packet* p) {
    if(selected==NoLink || passive) return Unsupported;
    if(!p || !valid_size(p->size)) return Error;
    return selected==I2c?i2c_send(*p):spi_send(*p);
}
int syncbus_poll(Packet* p) {
    if(!p) return Error;
    if(selected==NoLink || passive) return Empty;
    int rc=selected==I2c?i2c_poll(*p):spi_poll(*p);
    if(rc==Timeout) ++counts.timeouts;
    else if(rc==Error || rc==Overflow) ++counts.errors;
    return rc;
}
int syncbus_busy() {
    if(selected==NoLink || passive) return 0;
    return selected==I2c?i2c_busy():spi_busy();
}
void syncbus_stats(LinkStats* s) { if(s) *s=counts; }
