# GNU Arm для STM32F405RGT6

## Установка на Windows

1. Скачай **Arm GNU Toolchain 14.2.Rel1** для Windows x86-64 с целью **arm-none-eabi**. Выбери установщик или архив `arm-gnu-toolchain-14.2.rel1-mingw-w64-x86_64-arm-none-eabi.zip`. [Загрузки Arm](https://developer.arm.com/tools-and-software/gnu-toolchain#Downloads) · [Архив Arm 14.2.Rel1](https://armkeil.blob.core.windows.net/developer/Files/downloads/gnu/14.2.rel1/binrel/arm-gnu-toolchain-14.2.rel1-mingw-w64-x86_64-arm-none-eabi.zip)
2. Добавь каталог `bin` этой установки в пользовательский PATH через «Переменные среды» и открой новый терминал. Введи `where.exe arm-none-eabi-gcc` и `arm-none-eabi-gcc --version`. Ожидается Arm GNU Toolchain 14.2.Rel1, GCC 14.2.1.
3. Нужен Python 3.9 или новее. Проверь `py -3 --version` или `python --version`. Сборка использует стандартную библиотеку Python и GNU Arm. STM32CubeProgrammer нужен для прошивки через ST-Link.

## Первый HEX и выбор профиля

Переключись на ветку `feature/gnu-arm-build`. Выполни в PowerShell из каталога `Program/Diplom_F405`:

```powershell
.\tools\build_gnu.bat ALL --clean
```

Первый образ появится в `Build_GNU/ALL/Diplom_F405_ALL.hex`. BAT использует `py -3` либо `python`. При передаче пути установки с пробелами заключи его в кавычки:

```powershell
.\tools\build_gnu.bat ALL --toolchain-bin "C:\Program Files\Arm GNU Toolchain\14.2 rel1\bin"
```

| Команда из каталога проекта | Назначение |
|---|---|
| `.\tools\build_gnu.bat ALL` | Все режимы и интерфейсы в одном образе |
| `.\tools\build_gnu.bat BASE` | Базовый обмен |
| `.\tools\build_gnu.bat HMAC` | Профиль HMAC-SHA-256 |
| `.\tools\build_gnu.bat ASCON` | Профиль Ascon-AEAD128 |
| `.\tools\build_gnu.bat all-profiles --clean` | Чистая сборка четырех образов |
| `.\tools\build_gnu.bat all-profiles --clean-only` | Удалить выходные файлы четырех профилей без сборки |

В Linux вызови `python3 tools/build_gnu.py all-profiles --clean`. Списки исходников, include paths и define берутся из соответствующих проектов Keil. GNU заменяет ARMASM startup своим файлом и добавляет ограниченную реализацию `_sbrk` для зарезервированной кучи. Компиляция и линковка используют GNU, C99 и C++98 без исключений и RTTI. Проверка образов после сборки всех профилей доступна командой `py -3 tests/check_gnu.py` или `python3 tests/check_gnu.py`, с тем же параметром `--toolchain-bin` при необходимости.

## Выходные файлы и память

Каждый каталог `Build_GNU/<PROFILE>` содержит `obj/`, `build.log` и файлы `Diplom_F405_<PROFILE>.elf`, `.hex`, `.bin`, `.map`. Скрипт перекомпилирует все единицы выбранного профиля и прекращает работу при ошибке с ненулевым кодом возврата.

- ELF нужен для отладки и анализа символов. MAP и строки FLASH/SRAM/STACK/CCM в логе показывают распределение памяти. FLASH включает загрузочный образ `.data` и выравнивание. SRAM включает 1024 Б heap, отдельный регион STACK резервирует 4096 Б. Они вместе занимают часть основной SRAM 128 КиБ. CCM 64 КиБ остается свободной.
- HEX содержит адреса. BIN начинается с адреса `0x08000000`, который нужно указать при прошивке сырого BIN. Размер файла HEX не отражает занятость Flash.

## Прошивка через ST-Link

1. Подключи плату и ST-Link по SWD согласно [распиновке](BOARD.md). Проверь общий GND и питание цели.
2. В STM32CubeProgrammer выбери **ST-LINK**, порт **SWD**, затем **Connect**. В разделе **Erasing & Programming** укажи свежий `Diplom_F405_ALL.hex`, включи проверку после записи и выполни **Start Programming**.
3. После успешной проверки сбрось плату и открой диагностический порт J4. Начни с [QUICK_START](../QUICK_START.md), затем проверь обмен между платами по [плану приемки](../TEST_PLAN.md).

[Руководство STM32CubeProgrammer](https://www.st.com/resource/en/user_manual/dm00403500.pdf)

## Диагностика

| Сообщение | Что проверить |
|---|---|
| `arm-none-eabi-* not found` или другая версия GCC | Новый терминал, порядок PATH и наличие нужных исполняемых файлов в одном каталоге. При необходимости используй `--toolchain-bin`. |
| Ошибка с `nano.specs` или хедерами | Проверь целевой пакет `arm-none-eabi` и полноту установки. |
| Повтор объекта или отсутствующий исходник | Запусти `python3 tests/check_project.py` и проверь измененный `.uvproj`. |
| Ошибка компиляции или линковки | Открой `Build_GNU/<PROFILE>/build.log` и найди первую ошибку. Превышение Flash или RAM завершает линковку с ошибкой. |
| ST-Link не видит цель | Проверь питание, SWDIO, SWCLK и GND. Снизь частоту SWD. При подключенном NRST можно проверить Connect Under Reset. |
| После Verify нет ответа CLI | Проверь сброс, стартовую индикацию и UART6/J4. Для отладки сохрани ELF, MAP и журнал прошивки. |

Keil µVision 4/5 и ARMCC остаются доступны. [Инструкция Keil](KEIL.md)
