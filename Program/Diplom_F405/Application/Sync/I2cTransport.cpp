#include "internal.hpp"
#include "i2c.h"

namespace {
using namespace sync_io;
enum MasterState { Free, BusFree, Start, Address, WriteBytes, WriteDrain,
                   ReadBytes, ReadLastTwo, Stopping, StatusDelay };
enum Operation { Request, ReadLength, ReadPayload };
enum SlaveState { Listening, Receiving, SendingLength, SendingPayload };
const uint8_t addressByte=0x42u<<1;
const uint32_t errorBits=I2C_SR1_BERR|I2C_SR1_ARLO|I2C_SR1_OVR|I2C_SR1_TIMEOUT;
int owner;
MasterState master;
SlaveState slave;
Operation op;
uint8_t wire[105];
Packet reply;
uint16_t pos, size;
bool deliverBody, oversized;
uint32_t started, transactionTime, offerTime, lastProbe;
uint8_t advertised;
struct Timing { uint32_t cr2,ccr,trise,oar1; } timing;

void resetEngine() {
    // Drop a partial transaction. MSP keeps both pins open drain.
    __HAL_RCC_I2C1_FORCE_RESET(); __HAL_RCC_I2C1_RELEASE_RESET();
    I2C1->CR2=timing.cr2; I2C1->CCR=timing.ccr;
    I2C1->TRISE=timing.trise; I2C1->OAR1=timing.oar1;
    I2C1->CR1=I2C_CR1_PE | (owner==Receiver?I2C_CR1_ACK:0);
    master=Free; slave=Listening; reply.size=0;
    pos=size=0; deliverBody=oversized=false;
}
int abortTransfer(int rc) {
    // If arbitration was lost the peripheral is no longer bus master.
    if(owner==Sender && (I2C1->SR2&I2C_SR2_MSL)) I2C1->CR1|=I2C_CR1_STOP;
    resetEngine();
    return rc;
}
void begin(Operation operation) {
    op=operation; master=BusFree; pos=0;
    if(op==ReadLength) size=1;
}
void takeByte() { wire[pos++]=(uint8_t)I2C1->DR; }
int masterPoll(Packet& p) {
    if(master==Free) return Empty;
    uint32_t now=board_us();
    if(expired(now,started,transfer_limit_us)) return abortTransfer(Timeout);
    uint32_t sr=I2C1->SR1;
    if(sr & (errorBits|I2C_SR1_AF)) return abortTransfer(Error);
    switch(master) {
    case StatusDelay:
        if(expired(now,lastProbe,1000)) begin(ReadLength);
        break;
    case BusFree:
        if(!(I2C1->SR2&I2C_SR2_BUSY) && !(I2C1->CR1&I2C_CR1_STOP)) {
            I2C1->CR1&=~I2C_CR1_POS;
            I2C1->CR1|=I2C_CR1_START;
            master=Start;
        }
        break;
    case Start:
        if(sr&I2C_SR1_SB) {
            I2C1->DR=addressByte|(op!=Request);
            master=Address;
        }
        break;
    case Address:
        if(sr&I2C_SR1_ADDR) {
            // Last-byte ACK/POS must be selected before ADDR is cleared.
            if(op!=Request) {
                if(size==2) I2C1->CR1|=I2C_CR1_POS;
                if(size<=2) I2C1->CR1&=~I2C_CR1_ACK;
                else I2C1->CR1|=I2C_CR1_ACK;
            }
            (void)I2C1->SR2;
            if(op==Request) master=WriteBytes;
            else if(size==2) master=ReadLastTwo;
            else {
                if(size==1) I2C1->CR1|=I2C_CR1_STOP;
                master=ReadBytes;
            }
        }
        break;
    case WriteBytes:
        if(sr&I2C_SR1_TXE) {
            I2C1->DR=wire[pos++];
            if(pos==size) master=WriteDrain;
        }
        break;
    case WriteDrain:
        if(sr&I2C_SR1_BTF) { I2C1->CR1|=I2C_CR1_STOP; master=Stopping; }
        break;
    case ReadBytes:
        if(size-pos==3) {
            if(sr&I2C_SR1_BTF) {
                I2C1->CR1&=~I2C_CR1_ACK;
                takeByte(); master=ReadLastTwo;
            }
        } else if(sr&I2C_SR1_RXNE) {
            takeByte();
            if(pos==size) master=Stopping;
        }
        break;
    case ReadLastTwo:
        if(sr&I2C_SR1_BTF) {
            I2C1->CR1|=I2C_CR1_STOP;
            takeByte(); takeByte(); master=Stopping;
        }
        break;
    case Stopping:
        if((I2C1->CR1&I2C_CR1_STOP) || (I2C1->SR2&I2C_SR2_BUSY)) break;
        ++counts.frames; counts.bytes+=size;
        if(op==Request) {
            ++counts.tx; master=StatusDelay; lastProbe=now;
        } else if(op==ReadLength) {
            if(wire[0]==0) { master=StatusDelay; lastProbe=now; }
            else if(valid_size(wire[0])) { size=wire[0]; begin(ReadPayload); }
            else return abortTransfer(Error);
        } else {
            memcpy(p.bytes,wire,size); p.size=size;
            ++counts.rx; master=Free; return Ok;
        }
        break;
    default: break;
    }
    return Empty;
}
void slaveReceiveByte() {
    uint8_t b=(uint8_t)I2C1->DR;
    if(pos<sizeof wire) wire[pos++]=b;
    else oversized=true;
}
int finishRead() {
    I2C1->SR1=~(uint32_t)I2C_SR1_AF;
    ++counts.frames;
    if(slave==SendingLength) {
        ++counts.bytes;
        deliverBody=advertised!=0;
    } else if(slave==SendingPayload) {
        // DR may be prefetched. TX counters describe offered data; only a verified
        // reply at A proves complete end-to-end delivery.
        bool complete=pos>=reply.size;
        if(complete) { counts.bytes+=reply.size; ++counts.tx; }
        reply.size=0; deliverBody=false;
        if(!complete) { slave=Listening; return Error; }
    } else return abortTransfer(Error);
    slave=Listening;
    return Empty;
}
int slavePoll(Packet& p) {
    uint32_t now=board_us();
    if((slave!=Listening && expired(now,transactionTime,transfer_limit_us)) ||
       (reply.size && expired(now,offerTime,transfer_limit_us)))
        return abortTransfer(Timeout);
    uint32_t sr=I2C1->SR1;
    if(sr&errorBits) return abortTransfer(Error);
    if(sr&I2C_SR1_AF) return finishRead(); // Terminal master NACK.
    if(slave==Receiving && (sr&I2C_SR1_RXNE)) {
        slaveReceiveByte();
        // Drain the second byte at BTF before consuming STOPF.
        if(I2C1->SR1&I2C_SR1_RXNE) slaveReceiveByte();
    }
    if(sr&I2C_SR1_STOPF) {
        (void)I2C1->SR1;
        I2C1->CR1|=I2C_CR1_PE;
        if(slave==Receiving) {
            slave=Listening; ++counts.frames; counts.bytes+=pos;
            if(oversized || pos<2 || !valid_size(wire[0]) || pos!=1u+wire[0]) return Error;
            p.size=wire[0]; memcpy(p.bytes,wire+1,p.size);
            ++counts.rx; return Ok;
        }
        return Empty;
    }
    if(sr&I2C_SR1_ADDR) {
        bool reading=(I2C1->SR2&I2C_SR2_TRA)!=0; // Release address stretch.
        if(slave!=Listening) return abortTransfer(Error);
        pos=0; oversized=false; transactionTime=now;
        if(!reading) {
            reply.size=0; deliverBody=false; slave=Receiving;
        } else if(deliverBody && reply.size) slave=SendingPayload;
        else { advertised=(uint8_t)reply.size; slave=SendingLength; }
    }
    if((slave==SendingLength || slave==SendingPayload) && (I2C1->SR1&I2C_SR1_TXE)) {
        uint8_t b=0;
        if(slave==SendingLength) b=advertised;
        else if(pos<reply.size) b=reply.bytes[pos++];
        I2C1->DR=b;
    }
    return Empty;
}
}
namespace sync_io {
int i2c_open(int role,uint32_t speed) {
    if(speed && speed!=100000 && speed!=400000) return Unsupported;
    owner=role;
    hi2c1.Instance=I2C1;
    hi2c1.Init.ClockSpeed=speed?speed:100000;
    hi2c1.Init.DutyCycle=I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1=role==Receiver?addressByte:0;
    hi2c1.Init.OwnAddress2=0;
    hi2c1.Init.AddressingMode=I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode=I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.GeneralCallMode=I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode=I2C_NOSTRETCH_DISABLE;
    if(HAL_I2C_Init(&hi2c1)!=HAL_OK) { i2c_close(); return Error; }
    HAL_NVIC_DisableIRQ(I2C1_EV_IRQn); HAL_NVIC_DisableIRQ(I2C1_ER_IRQn);
    timing.cr2=I2C1->CR2 & I2C_CR2_FREQ;
    timing.ccr=I2C1->CCR; timing.trise=I2C1->TRISE; timing.oar1=I2C1->OAR1;
    resetEngine();
    return Ok;
}
void i2c_close() {
    if(owner==Sender && (I2C1->SR2&I2C_SR2_MSL)) I2C1->CR1|=I2C_CR1_STOP;
    I2C1->CR1&=~I2C_CR1_PE;
    HAL_I2C_DeInit(&hi2c1);
    HAL_NVIC_ClearPendingIRQ(I2C1_EV_IRQn); HAL_NVIC_ClearPendingIRQ(I2C1_ER_IRQn);
}
int i2c_send(const Packet& p) {
    if(owner==Sender) {
        if(master!=Free) return Busy;
        size=p.size+1; wire[0]=(uint8_t)p.size; memcpy(wire+1,p.bytes,p.size);
        started=board_us(); begin(Request);
    } else {
        if(reply.size || slave==Receiving || slave==SendingPayload) return Busy;
        reply=p; offerTime=board_us();
    }
    return Ok;
}
int i2c_poll(Packet& p) { return owner==Sender?masterPoll(p):slavePoll(p); }
bool i2c_busy() { return owner==Sender?master!=Free:(slave!=Listening || reply.size!=0); }
}
