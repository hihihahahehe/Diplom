# Diplom_F405 v0.2.0-rc.2

Образ для стенда на STM32F405RGT6. Обмен начинается после выбора роли и интерфейса через порт J4. Основная операция — установка уровня 0..100 в виртуальном регистре канала 0. Для сравнения предусмотрены BASE, HMAC-SHA-256 и Ascon-AEAD128.

1. Собери ALL через GNU Arm 14.2.Rel1 командой `tools\build_gnu.bat ALL --clean` на Windows или `python3 tools/build_gnu.py ALL --clean` на Linux. Первый HEX появится в `Build_GNU/ALL/Diplom_F405_ALL.hex`. [GNU Arm и прошивка через ST-Link](docs/GNU_ARM.md) · [Альтернативная сборка Keil 4/5](docs/KEIL.md)
2. Начать с QUICK_START.md. Подключения по таблице цепей платы приведены в docs/BOARD.md. Открыть TEST_PLAN.md для приемки и проведения серии.
3. На ПК выполнить `sh tests/run.sh` из каталога проекта (Linux, C/C++, Python 3). BUILD_REPORT.md перечисляет выполненные проверки. STATUS.md фиксирует ограничения.

Application содержит прикладной цикл, драйверы и протокол. Src/Inc содержат настройки STM32, Drivers — исходный HAL/CMSIS, GNU — startup и размещение памяти для GCC, tools — скрипты сборки, MDK-ARM — проекты Keil. Файл .ioc оставлен для сверки. Все настройки роли и сеанса находятся в RAM. После сброса начинают с idle. Список команд выводит help; подробности в docs/CLI.md. Документация по каждому адаптеру находится рядом с исходниками.
