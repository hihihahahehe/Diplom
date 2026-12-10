#include "internal.hpp"
#include "spi.h"

namespace {
using namespace sync_io;
enum MasterState { Available, Writing, AwaitReady, Reading, ReadyRelease };
SPI_HandleTypeDef* port;
GPIO_TypeDef* pins;
uint16_t cs, readyPin;
int instance, owner;
MasterState masterState;
uint32_t started;
uint8_t wire[105];
unsigned offset, total;
bool inflight;
volatile uint8_t received[105];
volatile unsigned rxCount, queued;
volatile bool wireFault;
bool offering, slaveActive, quarantine;

IRQn_Type vector() { return instance==Spi1?SPI1_IRQn:SPI2_IRQn; }
bool ready() { return HAL_GPIO_ReadPin(GPIOC,readyPin)==GPIO_PIN_SET; }
bool selected() { return HAL_GPIO_ReadPin(pins,cs)==GPIO_PIN_RESET; }
void setReady(bool high) { HAL_GPIO_WritePin(GPIOC,readyPin,high?GPIO_PIN_SET:GPIO_PIN_RESET); }
void select(bool active) { HAL_GPIO_WritePin(pins,cs,active?GPIO_PIN_RESET:GPIO_PIN_SET); }
void pinMode(GPIO_TypeDef* bank,uint16_t mask,uint32_t mode) {
    GPIO_InitTypeDef c;
    memset(&c,0,sizeof c);
    c.Pin=mask; c.Mode=mode; c.Pull=GPIO_NOPULL; c.Speed=GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(bank,&c);
}
void writeByte(uint8_t v) { *reinterpret_cast<volatile uint8_t*>(&port->Instance->DR)=v; }
uint8_t readByte() { return *reinterpret_cast<volatile uint8_t*>(&port->Instance->DR); }

// RCC reset also clears the slave shift/holding registers after a truncated transfer.
void resetEngine() {
    if(instance==Spi1) {
        __HAL_RCC_SPI1_FORCE_RESET(); __HAL_RCC_SPI1_RELEASE_RESET();
    } else {
        __HAL_RCC_SPI2_FORCE_RESET(); __HAL_RCC_SPI2_RELEASE_RESET();
    }
    port->Instance->CR1=port->Init.Mode|port->Init.NSS|port->Init.BaudRatePrescaler;
    port->Instance->CR1|=SPI_CR1_SPE;
    rxCount=queued=0; wireFault=false;
    port->Instance->CR2=(owner==Receiver)?(SPI_CR2_RXNEIE|SPI_CR2_ERRIE):0;
}
int prescaler(uint32_t clock,uint32_t speed) {
    for(unsigned i=0;i<8;i++) if(speed==clock/(2u<<i)) return (int)(i<<3);
    return -1;
}
void serviceSlave() {
    SPI_TypeDef* hw=port->Instance;
    uint32_t sr=hw->SR;
    if(sr & (SPI_SR_OVR|SPI_SR_MODF|SPI_SR_CRCERR)) {
        wireFault=true;
        hw->CR2=0;
        return;
    }
    if(sr&SPI_SR_RXNE) {
        uint8_t b=readByte();
        if(rxCount<sizeof received) received[rxCount++]=b;
        else wireFault=true;
    }
    if((hw->CR2&SPI_CR2_TXEIE) && (hw->SR&SPI_SR_TXE)) {
        if(queued<total) writeByte(wire[queued++]);
        if(queued==total) hw->CR2&=~SPI_CR2_TXEIE;
    }
}
int slavePoll(Packet& p) {
    bool active=selected();
    uint32_t now=board_us();
    if(quarantine) {
        if(!active) { resetEngine(); quarantine=false; }
        return Empty;
    }
    if(!slaveActive && (active || rxCount || wireFault)) {
        slaveActive=true;
        if(!offering) started=now;
    }
    if(!slaveActive && !offering) return Empty;
    bool late=expired(now,started,transfer_limit_us);
    if(active && !late && !wireFault) return Empty;
    if(!active && !slaveActive && !late) return Empty;

    HAL_NVIC_DisableIRQ(vector());
    if(port->Instance->SR & SPI_SR_RXNE) serviceSlave();
    unsigned n=rxCount;
    int result=Error;
    if(late) result=Timeout;
    else if(!wireFault && !active && n>0) {
        ++counts.frames; counts.bytes+=n;
        if(offering) {
            if(n==total) { ++counts.tx; result=Empty; }
        } else if(valid_size(received[0]) && n==1u+received[0]) {
            p.size=received[0];
            for(unsigned i=0;i<p.size;i++) p.bytes[i]=received[1+i];
            ++counts.rx;
            result=Ok;
        }
    }
    setReady(false);
    offering=slaveActive=false;
    if(active) {
        quarantine=true;
        port->Instance->CR2=0;
    } else resetEngine();
    HAL_NVIC_EnableIRQ(vector());
    return result;
}
int masterPoll(Packet& p) {
    if(masterState==Available) return Empty;
    uint32_t now=board_us();
    if(expired(now,started,transfer_limit_us)) {
        select(false); resetEngine(); masterState=Available;
        return Timeout;
    }
    if(masterState==ReadyRelease) {
        if(!ready()) masterState=Available;
        return Empty;
    }
    if(masterState==AwaitReady) {
        if(!ready()) return Empty;
        offset=0; total=1; inflight=false;
        select(true); masterState=Reading; started=now;
    }
    SPI_TypeDef* hw=port->Instance;
    if(hw->SR & (SPI_SR_OVR|SPI_SR_MODF|SPI_SR_CRCERR)) {
        select(false); resetEngine(); masterState=Available; return Error;
    }
    // One byte in flight per poll. NSS stays low throughout a whole object.
    if(inflight && (hw->SR&SPI_SR_RXNE)) {
        uint8_t b=readByte();
        if(masterState==Reading) {
            wire[offset]=b;
            if(offset==0) {
                if(!valid_size(b)) { select(false); resetEngine(); masterState=ReadyRelease; return Error; }
                total=1u+b;
            }
        }
        ++offset; inflight=false;
    }
    if(!inflight && offset<total && (hw->SR&SPI_SR_TXE)) {
        writeByte(masterState==Writing?wire[offset]:0xff);
        inflight=true;
    }
    if(offset==total && !inflight && !(hw->SR&SPI_SR_BSY)) {
        select(false); ++counts.frames; counts.bytes+=total; started=now;
        if(masterState==Writing) {
            ++counts.tx; masterState=AwaitReady;
        } else {
            p.size=wire[0]; memcpy(p.bytes,wire+1,p.size);
            ++counts.rx; masterState=ReadyRelease; return Ok;
        }
    }
    return Empty;
}
}

extern "C" void sync_spi_irq(unsigned which) {
    if(port && owner==Receiver && ((which==1 && instance==Spi1)||(which==2 && instance==Spi2)))
        serviceSlave();
}
namespace sync_io {
int spi_open(int link,int role,uint32_t speed) {
    const uint32_t pclk=link==Spi1?HAL_RCC_GetPCLK2Freq():HAL_RCC_GetPCLK1Freq();
    int br=prescaler(pclk,speed?speed:1312500);
    if(br<0) return Unsupported;
    instance=link; owner=role;
    port=link==Spi1?&hspi1:&hspi2;
    pins=link==Spi1?GPIOA:GPIOB;
    cs=link==Spi1?GPIO_PIN_4:GPIO_PIN_12;
    readyPin=link==Spi1?SPI1_READY_Pin:SPI2_READY_Pin;
    port->Instance=link==Spi1?SPI1:SPI2;
    port->Init.Mode=role==Sender?SPI_MODE_MASTER:SPI_MODE_SLAVE;
    port->Init.NSS=role==Sender?SPI_NSS_SOFT:SPI_NSS_HARD_INPUT;
    port->Init.BaudRatePrescaler=(uint32_t)br;
    port->Init.Direction=SPI_DIRECTION_2LINES; port->Init.DataSize=SPI_DATASIZE_8BIT;
    port->Init.CLKPolarity=SPI_POLARITY_LOW; port->Init.CLKPhase=SPI_PHASE_1EDGE;
    port->Init.FirstBit=SPI_FIRSTBIT_MSB; port->Init.TIMode=SPI_TIMODE_DISABLE;
    port->Init.CRCCalculation=SPI_CRCCALCULATION_DISABLE; port->Init.CRCPolynomial=10;
    if(role==Sender) select(false);
    if(HAL_SPI_Init(port)!=HAL_OK) { spi_close(); return Error; }
    masterState=Available; offering=slaveActive=quarantine=false;
    if(role==Sender) {
        pinMode(pins,cs,GPIO_MODE_OUTPUT_PP);
        pinMode(GPIOC,readyPin,GPIO_MODE_INPUT);
    } else {
        setReady(false); pinMode(GPIOC,readyPin,GPIO_MODE_OUTPUT_PP);
    }
    resetEngine();
    return Ok;
}
void spi_close() {
    if(!port) return;
    HAL_NVIC_DisableIRQ(vector());
    port->Instance->CR2=0;
    if(owner==Sender) select(false); else setReady(false);
    HAL_SPI_DeInit(port);
    HAL_NVIC_ClearPendingIRQ(vector());
    pinMode(GPIOC,readyPin,GPIO_MODE_INPUT);
    port=0;
}
int spi_send(const Packet& p) {
    if(spi_busy() || (owner==Sender && ready())) return Busy;
    wire[0]=(uint8_t)p.size; memcpy(wire+1,p.bytes,p.size);
    total=1u+p.size; offset=0; started=board_us();
    if(owner==Sender) {
        inflight=false; select(true); masterState=Writing;
    } else {
        HAL_NVIC_DisableIRQ(vector());
        if(selected() || rxCount) { HAL_NVIC_EnableIRQ(vector()); return Busy; }
        offering=true; queued=1;
        writeByte(wire[0]);
        port->Instance->CR2|=SPI_CR2_TXEIE;
        HAL_NVIC_EnableIRQ(vector()); setReady(true);
    }
    return Ok;
}
int spi_poll(Packet& p) { return owner==Sender?masterPoll(p):slavePoll(p); }
bool spi_busy() {
    return owner==Sender?masterState!=Available:(offering || slaveActive || quarantine || selected() || rxCount);
}
}
