STM32F405RGT6, HSE 8 МГц, ядро 168 МГц. TIM2 1 МГц. В PCB/diplom.zip производственные Gerber, сверловка и список цепей. Отдельного schem.pdf в дереве нет. Основа распиновки — корневой AGENTS.md и конфигурация проекта.
J3 UART PA2/PA3; J4 CLI PC6/PC7; J9 RS485 PB10/PB11, DIR PA8; J5 SPI1 PA4..7, READY PC5; J6 SPI2 PB12..15, READY PC4; J7 I2C PB6/PB7; J8 CAN PB8/PB9. PB0/PB1 LED. J11 PC0..3 маркеры. DIP1/2 терминаторы CAN/RS485, DIP3/4 подтяжки I2C. Один master. У тестового узла C входы пассивны. SWD и NRST зарезервированы.

## Контакты по списку цепей платы

| Разъем | Контакт и имя цепи в EasyEDA |
|---|---|
| DIP_SW1 | 1=$3N11, 2=$3N21 |
| DIP_SW2 | 1=$3N10, 2=$3N22 |
| DIP_SW3 | 1=I2C_SCL, 2=$3N9 |
| DIP_SW4 | 1=I2C_SDA, 2=$3N8 |
| J1 | 1=$2N107, 2=$2N103, 3=GND, 4=$2N101, 5=NET_1, 6=GND |
| J2 | 1=+5V, 2=GND |
| J3 | 1=GND, 2=UART2_RX, 3=UART2_TX |
| J4 | 1=GND, 2=UART6_RX, 3=UART6_TX |
| J5 | 1=GND, 2=SPI1_READY, 3=SPI1_MOSI, 4=SPI1_MISO, 5=SPI1_SCK, 6=SPI1_NSS |
| J6 | 1=GND, 2=SPI2_READY, 3=SPI2_MOSI, 4=SPI2_MISO, 5=SPI2_SCK, 6=SPI2_NSS |
| J7 | 1=I2C_SCL, 2=I2C_SDA, 3=GND |
| J8 | 1=$3N20, 2=$3N21, 3=GND |
| J9 | 1=$3N19, 2=$3N22, 3=GND |
| J11 | 1=DBG1, 2=DBG2, 3=DBG3, 4=DBG4, 5=GND, 6=GND |
| J12 | 1=+5V, 2=+3.3V, 3=GND, 4=GND |
