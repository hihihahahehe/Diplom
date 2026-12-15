// Linux host register fixtures for transitions in the production drivers.
#include "../internal.hpp"
#include "spi.h"
#include "i2c.h"
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>

SPI_HandleTypeDef hspi1,hspi2;
I2C_HandleTypeDef hi2c1;
static uint32_t now;
uint32_t board_us() { return now; }
extern "C" uint32_t HAL_RCC_GetPCLK1Freq() { return 42000000; }
extern "C" uint32_t HAL_RCC_GetPCLK2Freq() { return 84000000; }
extern "C" void HAL_NVIC_ClearPendingIRQ(IRQn_Type) {}
extern "C" void HAL_NVIC_DisableIRQ(IRQn_Type) {}
extern "C" void HAL_NVIC_EnableIRQ(IRQn_Type) {}
extern "C" void HAL_GPIO_Init(GPIO_TypeDef*,GPIO_InitTypeDef*) {}
extern "C" GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef* p,uint16_t n) {
    return p->ODR&n?GPIO_PIN_SET:GPIO_PIN_RESET;
}
extern "C" void HAL_GPIO_WritePin(GPIO_TypeDef* p,uint16_t n,GPIO_PinState v) {
    if(v==GPIO_PIN_SET) p->ODR|=n; else p->ODR&=~n;
}
extern "C" HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef*) { return HAL_OK; }
extern "C" HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef*) { return HAL_OK; }
extern "C" HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef*) { return HAL_OK; }
extern "C" HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef*) { return HAL_OK; }

static Packet out;
static void spiEvent(SPI_TypeDef* spi,uint32_t status,uint8_t data,int expected) {
    spi->SR=status; spi->DR=data;
    assert(syncbus_poll(&out)==expected);
}
static void checkSpi(int link) {
    SPI_TypeDef* spi=link==Spi1?SPI1:SPI2;
    uint16_t ready=link==Spi1?SPI1_READY_Pin:SPI2_READY_Pin;
    assert(syncbus_open(link,Sender,17)==Unsupported);
    assert(syncbus_open(link,Sender,1312500)==Ok);
    Packet p={{0x39},1};
    assert(syncbus_send(&p)==Ok);
    assert(syncbus_send(&p)==Busy);
    spiEvent(spi,SPI_SR_TXE,0,Empty);
    assert(spi->DR==1);
    spiEvent(spi,SPI_SR_RXNE|SPI_SR_TXE,0,Empty);
    assert(spi->DR==0x39);
    spiEvent(spi,SPI_SR_RXNE,0,Empty);
    GPIOC->ODR|=ready;
    spiEvent(spi,SPI_SR_TXE,0,Empty);
    assert(spi->DR==0xff);
    spiEvent(spi,SPI_SR_TXE|SPI_SR_RXNE,1,Empty);
    spiEvent(spi,SPI_SR_RXNE,0x93,Ok);
    assert(out.size==1 && out.bytes[0]==0x93);
    GPIOC->ODR&=~ready;
    spiEvent(spi,0,0,Empty);
    LinkStats s;
    syncbus_stats(&s); assert(s.tx==1 && s.rx==1 && s.frames==2 && s.bytes==4);
    now=0xfffffff0u;
    assert(syncbus_send(&p)==Ok);
    now+=100001;
    assert(syncbus_poll(&out)==Timeout);
    assert(!syncbus_busy());
    syncbus_close();
}

static void i2cEvent(uint32_t status,uint8_t data,int expected) {
    I2C1->SR1=status; I2C1->DR=data;
    assert(syncbus_poll(&out)==expected);
}
static void startI2c(bool read) {
    i2cEvent(0,0,Empty);
    i2cEvent(I2C_SR1_SB,0,Empty);
    assert(I2C1->DR==(unsigned)(read?0x85:0x84));
    i2cEvent(I2C_SR1_ADDR,0,Empty);
}
static void stopI2c(int expected) {
    assert(I2C1->CR1&I2C_CR1_STOP);
    I2C1->CR1&=~I2C_CR1_STOP;
    i2cEvent(0,0,expected);
}
static void checkI2c() {
    Packet p={{0x84},1};
    assert(syncbus_open(I2c,Sender,123)==Unsupported);
    assert(syncbus_open(I2c,Sender,100000)==Ok);
    assert(syncbus_send(&p)==Ok);
    startI2c(false);
    i2cEvent(I2C_SR1_TXE,0,Empty); assert(I2C1->DR==1);
    i2cEvent(I2C_SR1_TXE,0,Empty); assert(I2C1->DR==0x84);
    i2cEvent(I2C_SR1_BTF,0,Empty);
    stopI2c(Empty);
    for(int available=0;available<=1;++available) {
        now+=1000;
        i2cEvent(0,0,Empty);
        startI2c(true);
        i2cEvent(I2C_SR1_RXNE,(uint8_t)available,Empty);
        stopI2c(Empty);
    }
    startI2c(true);
    i2cEvent(I2C_SR1_RXNE,0x19,Empty);
    stopI2c(Ok);
    assert(out.bytes[0]==0x19 && out.size==1);
    LinkStats s;
    syncbus_stats(&s); assert(s.tx==1 && s.rx==1 && s.bytes==5 && s.frames==4);
    assert(syncbus_send(&p)==Ok);
    i2cEvent(I2C_SR1_AF,0,Error);
    assert(!syncbus_busy());
    syncbus_close();
}
int main() {
    // NOREPLACE makes an address collision a clean test failure.
    void* registers=mmap((void*)PERIPH_BASE,0x25000,PROT_READ|PROT_WRITE,
                          MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(registers==(void*)PERIPH_BASE);
    checkSpi(Spi1); checkSpi(Spi2); checkI2c();
    assert(syncbus_open(I2c,Test,100000)==Ok);
    Packet p={{1},1};
    assert(syncbus_send(&p)==Unsupported && !syncbus_busy());
    syncbus_close();
    assert(munmap(registers,0x25000)==0);
    puts("sync master register fixtures: PASS");
}
