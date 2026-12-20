# $\color{#00c853}{\text{Firmware in VSCode + Docker Build/Flash (AVR Example)}}$

ဤလမ်းညွှန်သည် MCU firmware ကို **VSCode** မှာ ရေးသားခြင်း၊ **Docker** ဖြင့်
`.hex` build လုပ်ပြီး host သို့ volume mount ဖြင့် ရယူခြင်း၊ host ရဲ့ serial port ကို
container ထဲ mount ပြီး **flash** လုပ်ခြင်းတို့ကို ဥပမာ **ATmega328P (Arduino Uno)**
နဲ့ ပြထားသည်။ အခြား board ဖြစ်လျှင် MCU/toolchain/port အမည်များကို ပြောင်းသုံးပါ။
Docker build နှင့် flash command များသည် Linux host ကို အခြေခံသည်။

---

## $\color{red}{\text{၁ ။ Firmware Project ဖွဲ့စည်းပုံ (အကြံပြုချက်)}}$

Project root ကို `firmware-blink/` ဟု ယူပြီး အောက်ပါအတိုင်း ခွဲထားပါ။

```text
firmware-blink/
├── Dockerfile
├── Makefile
├── include/
│   └── board.h
├── src/
│   └── main.c
├── out/                 # Docker build မှ .hex ရယူရန် host mount
└── .vscode/
    ├── c_cpp_properties.json
    └── tasks.json
```

- `src/main.c` — init + main loop ကိုသာ ရှင်းအောင်ထားပါ။
- `include/board.h` — pin, clock, peripheral mapping များကို စုထားပါ။
- Driver များ များလာလျှင် `src/led.c`, `src/uart.c` စသဖြင့် ခွဲပြီး
  `include/` ထဲမှာ header ထားပါ။ Business logic နှင့် hardware access ကို ခွဲပါ။
- ISR ထဲမှာ အလုပ်များမလုပ်ပါနှင့်; flag/queue ကိုသာ set လုပ်ပါ။
  ISR နှင့် main loop ကြား မျှဝေတဲ့ variable များကို `volatile` အသုံးပြုပါ။
- Compiler flag နှင့် toolchain version ကို `Dockerfile`/`Makefile` ထဲ သတ်မှတ်ထားပါ။

### ၁.၁ `include/board.h`

```c
#pragma once

#include <avr/io.h>

#define LED_DDR   DDRB
#define LED_PORT  PORTB
#define LED_PIN   PB5   /* Arduino Uno ရဲ့ D13 LED */
```

### ၁.၂ `src/main.c`

```c
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include "board.h"
#include <util/delay.h>

int main(void)
{
    LED_DDR |= (1 << LED_PIN);

    for (;;) {
        LED_PORT ^= (1 << LED_PIN);
        _delay_ms(500);
    }
}
```

### ၁.၃ `Makefile`

```make
MCU     ?= atmega328p
F_CPU   ?= 16000000UL
PORT    ?= /dev/ttyUSB0
BAUD    ?= 115200

CC      := avr-gcc
OBJCOPY := avr-objcopy
SIZE    := avr-size
AVRDUDE := avrdude

CFLAGS  := -Os -mmcu=$(MCU) -DF_CPU=$(F_CPU) -std=c11 -Wall -Wextra -Werror -Iinclude
SRCS    := $(wildcard src/*.c)
OBJS    := $(patsubst src/%.c,build/%.o,$(SRCS))
TARGET  := build/firmware

all: $(TARGET).hex

build:
	mkdir -p build

build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
	$(CC) -mmcu=$(MCU) $(OBJS) -o $@
	$(SIZE) --format=avr --mcu=$(MCU) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

flash: $(TARGET).hex
	$(AVRDUDE) -v -p $(MCU) -c arduino -P $(PORT) -b $(BAUD) \
		-U flash:w:$(TARGET).hex:i

clean:
	rm -rf build

.PHONY: all flash clean
```

---

## $\color{red}{\text{၂ ။ VSCode မှာ Firmware Code ရေးခြင်း}}$

1. `firmware-blink/` folder ကို VSCode မှာ **File → Open Folder** ဖြင့် ဖွင့်ပါ။
2. Extension များ:
   - **C/C++** (`ms-vscode.cpptools`) — IntelliSense, error highlighting
   - **Makefile Tools** (optional)
   - **PlatformIO IDE** (optional — PlatformIO သုံးချင်လျှင်)
3. Host မှာ `avr-gcc` မရှိလျှင် IntelliSense အတွက် (build ကို Docker နဲ့လုပ်မည်ဖြစ်၍)
   `sudo apt install gcc-avr avr-libc` ကို install လုပ်နိုင်သည်။

### ၂.၁ `.vscode/c_cpp_properties.json`

```json
{
  "version": 4,
  "configurations": [
    {
      "name": "AVR",
      "includePath": [
        "${workspaceFolder}/include",
        "${workspaceFolder}/src"
      ],
      "defines": [
        "F_CPU=16000000UL",
        "__AVR_ATmega328P__"
      ],
      "compilerPath": "/usr/bin/avr-gcc",
      "cStandard": "c11",
      "intelliSenseMode": "linux-gcc-x64"
    }
  ]
}
```

### ၂.၂ `.vscode/tasks.json` (Docker Build / Flash)

`Ctrl+Shift+B` ဖြင့် build လုပ်နိုင်ပြီး **Terminal → Run Task** မှ flash task ကို run နိုင်သည်။
Serial port အမည် (`/dev/ttyUSB0` / `/dev/ttyACM0`) ကို မိမိ board အလိုက် ပြောင်းပါ။

```json
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "Firmware: Docker Build (.hex)",
      "type": "shell",
      "command": "docker run --rm --user \"$(id -u):$(id -g)\" -e HOME=/tmp -v \"${workspaceFolder}:/work\" -v \"${workspaceFolder}/out:/out\" -w /work romrobotics/avr-firmware-builder bash -lc 'make && mkdir -p /out && cp build/firmware.hex /out/firmware.hex'",
      "group": {
        "kind": "build",
        "isDefault": true
      },
      "problemMatcher": []
    },
    {
      "label": "Firmware: Docker Flash",
      "type": "shell",
      "command": "docker",
      "args": [
        "run", "--rm",
        "--device=/dev/ttyUSB0:/dev/ttyUSB0",
        "-v", "${workspaceFolder}:/work",
        "-w", "/work",
        "romrobotics/avr-firmware-builder",
        "avrdude", "-v", "-p", "atmega328p", "-c", "arduino",
        "-P", "/dev/ttyUSB0", "-b", "115200",
        "-U", "flash:w:build/firmware.hex:i"
      ],
      "problemMatcher": []
    }
  ]
}
```

> Build task ကို run မီ `mkdir -p out` လုပ်ထားပါ။ `--user "$(id -u):$(id -g)"`
> ကို ဖယ်ထားလျှင် `out/` ထဲက file များ root ownership ဖြစ်နိုင်သည်။

---

## $\color{red}{\text{၃ ။ Docker Image ဆောက်ခြင်း}}$

### ၃.၁ `Dockerfile`

```dockerfile
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        gcc-avr \
        avr-libc \
        binutils-avr \
        avrdude \
        make \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
```

### ၃.၂ Image build

```bash
cd ~/firmware-blink
docker build -t romrobotics/avr-firmware-builder .
```

---

## $\color{red}{\text{၄ ။ Docker run ဖြင့် Firmware Build နှင့် `.hex` ရယူခြင်း}}$

Source folder ကို container `/work` ထဲ mount ပြီး output folder ကို `/out` ထဲ
mount ကာ `.hex` ကို host သို့ ရယူသည်။

```bash
cd ~/firmware-blink
mkdir -p out

docker run --rm \
  --user "$(id -u):$(id -g)" \
  -e HOME=/tmp \
  -v "$PWD:/work" \
  -v "$PWD/out:/out" \
  -w /work \
  romrobotics/avr-firmware-builder \
  bash -lc 'make clean && make && mkdir -p /out && cp build/firmware.hex /out/firmware.hex'

ls -l out/firmware.hex
sha256sum out/firmware.hex
```

- `-v "$PWD:/work"` — source code ကို container ထဲ ထည့်ရန်
- `-v "$PWD/out:/out"` — ထွက်လာတဲ့ `.hex` ကို host `out/` ထဲ ရယူရန်
- `OUT` ကို တခြားနေရာသို့ လိုချင်လျှင် `-v /path/to/hex-out:/out` ဟု ပြောင်းပါ။
- Container မပါဘဲ host မှာ `out/firmware.hex` ကို စစ်ရန်:
  `file out/firmware.hex`, `head -n 2 out/firmware.hex` (Intel HEX format ဖြစ်ရမည်)။

`build/` ကို host ထဲမှာပဲ ထားချင်လျှင် `-v "$PWD:/work"` တစ်ခုတည်းနဲ့
`build/firmware.hex` ကို host `build/` ထဲမှာ တွေ့နိုင်သည်။

---

## $\color{red}{\text{၅ ။ Docker run ဖြင့် Firmware Flash လုပ်ခြင်း}}$

### ၅.၁ Serial port စစ်ဆေးခြင်း

USB cable ကို board နဲ့ ချိတ်ပြီး host မှာ port ကို ရှာပါ။

```bash
ls -l /dev/ttyUSB0 /dev/ttyACM0 2>/dev/null || true
ls -l /dev/serial/by-id/ 2>/dev/null || true
dmesg | tail -20
```

- CH340/FTDI clone board များ: များသောအားဖြင့် `/dev/ttyUSB0`
- Arduino Uno/Mega များ: များသောအားဖြင့် `/dev/ttyACM0`
- ကိုယ့် board ရဲ့ port အမည်ကို command အောက်ပါ `PORT` နေရာမှာ ထည့်ပါ။

Host user ကို serial port အသုံးပြုခွင့်ပေးရန် (တစ်ကြိမ်သာ):

```bash
sudo usermod -aG dialout "$USER"
newgrp dialout
```

### ၅.၂ Flash command

```bash
cd ~/firmware-blink
PORT=/dev/ttyUSB0   # /dev/ttyACM0 ဖြစ်နိုင်သည်

docker run --rm \
  --device="${PORT}:${PORT}" \
  -v "$PWD:/work" \
  -w /work \
  romrobotics/avr-firmware-builder \
  avrdude -v -p atmega328p -c arduino \
    -P "$PORT" -b 115200 \
    -U flash:w:build/firmware.hex:i
```

- `--device="${PORT}:${PORT}"` — host serial port ကို container ထဲ mount လုပ်ခြင်း
- `--privileged` မလိုပါ; `--device` ဖြင့်သာ လိုအပ်တဲ့ port တစ်ခုကို ပေးပါ။
- Board အလိုက် `-p` (MCU), `-c` (programmer), `-b` (baud) ပြောင်းပါ:
  - ATmega328P Uno: `-p atmega328p -c arduino -b 115200`
  - ATmega2560 Mega: `-p atmega2560 -c wiring -b 115200`
  - Clone Uno အဟောင်း: baud ကို `57600` စမ်းပါ
- ESP32 စသည့် board များမှာ `.hex` အစား `.bin` ဖြစ်ပြီး `esptool` သုံးရမည်။
  STM32 များမှာ `arm-none-eabi-gcc` + `st-flash`/OpenOCD သုံးပြီး
  USB/ST-Link device ကို `--device` ဖြင့် mount ပေးရမည်။
- Docker Desktop (macOS/Windows) မှ USB serial device mount မရနိုင်ပါ။
  ဤနည်းလမ်းသည် Linux host Docker အတွက် ဖြစ်သည်။

---

## $\color{red}{\text{၆ ။ ပြဿနာများ ရှာဖွေခြင်း}}$

| ပြဿနာ | ဖြေရှင်းနည်း |
|---|---|
| `out/firmware.hex` မရှိ | `make` fail မဖြစ်လား terminal output စစ်ပါ; volume path `${PWD}` မှန်ကြောင်း စစ်ပါ |
| `avrdude: ser_open(): can't open device` | `--device` path, port အမည်, board ချိတ်ထားမှုနဲ့ host `dialout` permission စစ်ပါ |
| `stk500_recv(): programmer is not responding` | `-c`/`-b` မှန်ကြောင်း၊ port မှန်ကြောင်း၊ bootloader reset ဖြစ်ကြောင်း စစ်ပါ |
| Permission denied (host) | `ls -l "$PORT"`; user ကို `dialout` group ထဲထည့်ပြီး logout/login ပြန်လုပ်ပါ |
| Host မှာ root-owned files | `docker run` မှာ `--user "$(id -u):$(id -g)" -e HOME=/tmp` ထည့်ပါ |
| `avr-gcc: not found` (VSCode) | IntelliSense အတွက် host မှာ `gcc-avr`/`avr-libc` install လုပ်ပါ; actual build ကို Docker နဲ့လုပ်ပါ |

---

## $\color{red}{\text{၇ ။ ဆက်စပ်စာတမ်းများ}}$

- QGC Ubuntu build/Docker: [`01_ubuntu_build.md`](./01_ubuntu_build.md)
- Debug flags: [`12_debug.md`](./12_debug.md)
