<div align="center">
  <img src="assets/banner.png" alt="ChiplessLRS, Der RC-Modellbauer" width="100%" />

  <p><strong>An ExpressLRS receiver with no radio chip</strong></p>
  <p>An ESP32 receives ExpressLRS 2.4 GHz packets with its own Wi-Fi radio.<br>The XIAO ESP32-S3 is a USB joystick for simulators or drives six servos, the ESP32-C3 SuperMini feeds a flight controller.</p>

  <p>
    <img src="https://img.shields.io/badge/chip-ESP32--S3%20%7C%20ESP32--C3-111111" alt="ESP32-S3 and ESP32-C3" />
    <img src="https://img.shields.io/badge/input-ELRS%204.x-6f42c1" alt="ELRS 4.x" />
    <img src="https://img.shields.io/badge/output-USB%20joystick%20%7C%20PWM%20%7C%20CRSF-orange" alt="USB joystick, PWM and CRSF" />
  </p>

  <p><strong>The only hardware you need:</strong> a Seeed Studio XIAO ESP32-S3 or an ESP32-C3 SuperMini board</p>
</div>

---

## What it is

ExpressLRS receivers normally pair a microcontroller with a dedicated LoRa radio chip.
ChiplessLRS has none: the ESP32 captures raw samples from its own 2.4 GHz Wi-Fi receiver,
demodulates the LoRa packets in software and follows the transmitter's frequency hopping.

There are three versions:

| | Servo PWM | CRSF | USB joystick |
| --- | --- | --- | --- |
| Board | XIAO ESP32-S3 | ESP32-C3 SuperMini | XIAO ESP32-S3 |
| Output | Channels 1 to 6 as 50 Hz servo PWM | CRSF to a flight controller, all 12 channels. Also channels 1 to 6 as 50 Hz servo PWM if switched on | USB game controller with all 12 channels, for FPV simulators |
| Signal loss | Servos go to the failsafe positions below | CRSF channels stop, so the flight controller applies its failsafe. Servos go to the positions below | After a second the sticks go to the middle, throttle and switches low |
| Telemetry to the radio | None, it only receives | Link quality, signal strength and SNR | None, it only receives |
| Telemetry ratio it was tested with | 1:2 | 1:2, 1:64 | 1:64 |

CRSF output for the ESP32-S3 is planned.

**Transmitter settings:** ExpressLRS 4.x, 2.4 GHz, 250 Hz packet rate, Wide switch mode, and the
telemetry ratio from the table.

This is a fork of [HoarderSam/ChiplessLRS](https://github.com/HoarderSam/ChiplessLRS) for ExpressLRS 4.x.
For a transmitter with 3.x use the original: the two versions can't talk to each other.

**Do not fly with it yet.** On the bench the ESP32-C3 receives an ExpressLRS 4.1.0 transmitter, with 94 to
99% of the packets in the last tests, its menu works, and it switches a CRSF switch module.
Not tested: CRSF into a flight controller, range, signal loss, the servo pulses of the ESP32-C3, and both ESP32-S3 versions on a real board. Those were only compared with the ExpressLRS
sources in simulation. Test without propellers.

Channel 5 is the arm state in ExpressLRS 4.x, and the CRSF output repeats it on channel 14.

## Wiring

### ESP32-S3: servos

| Channel | XIAO pin | On signal loss |
| --- | --- | --- |
| 1 | D0 | 1500 µs |
| 2 | D1 | 1500 µs |
| 3 (throttle) | D2 | 988 µs |
| 4 | D3 | 1500 µs |
| 5 | D4 | 1500 µs |
| 6 | D5 | 1500 µs |

Power the servos from their own 5 V supply and connect its ground to the XIAO's GND.

### ESP32-C3: flight controller

| SuperMini pin | Flight controller |
| --- | --- |
| 5V | 5V |
| G | GND |
| TX or 21 (GPIO21) | RX pad of a free UART |
| RX or 20 (GPIO20) | TX pad of the same UART |

Besides the channels and the link statistics, this port passes on the messages that the transmitter sends
to other devices, for example the commands for CRSF switch modules. There is no way back yet: telemetry
from the model and the menus of devices behind the receiver do not work, and GPIO20 is not read. Tried with
one switch module. A command takes about 0.1 s with a telemetry ratio of 1:8 or 1:2, and the better part of
a second with 1:64.

### ESP32-C3: servos

Set PWM to On in the menu described below. It works together with CRSF.

| Channel | SuperMini pin | On signal loss |
| --- | --- | --- |
| 1 | 0 | 1500 µs |
| 2 | 1 | 1500 µs |
| 3 (throttle) | 3 | 988 µs |
| 4 | 4 | 1500 µs |
| 5 | 5 | 1500 µs |
| 6 | 6 | 1500 µs |

The pulses start with the first packet from the transmitter. One second after the last one the positions
for signal loss apply. Power the servos from their own 5 V supply and connect its ground to G.

### ESP32-C3: settings in the ExpressLRS menu

With the receiver connected, open the ExpressLRS menu on the radio, then Other Devices, ChiplessLRS C3.
Changes apply at once and are kept.

| Entry | Options (default in bold) | What it does |
| --- | --- | --- |
| Telemetry | Often, **Normal**, Rare | How often the receiver answers. Each answer costs a stick update |
| TLM Power | **Normal**, -5 dB, -10 dB | Transmit power of the receiver. The effect has not been measured |
| LED | Off, **On** | Light the LED while connected |
| CH15/16 | Fixed, **LQ+RSSI** | Channels 15 and 16 in the middle, or link quality and signal strength |
| PWM | **Off**, On | Channels 1 to 6 as servo pulses, see above |
| Signal, Version | | To look at only |

## Flash your own board

### In your browser

Open the **[ChiplessLRS web flasher](https://ziege-one.github.io/ChiplessLRS/)**

### With esptool

1. Install esptool: `pip install esptool`
2. Plug in the board over USB-C and flash the full image (replace COM4 with your port).
   ESP32-S3, USB joystick:

   ```
   python -m esptool --chip esp32s3 --port COM4 write-flash 0x0 release/ChiplessLRS-joystick-full.bin
   ```

   ESP32-S3, servo PWM:

   ```
   python -m esptool --chip esp32s3 --port COM4 write-flash 0x0 release/ChiplessLRS-full.bin
   ```

   ESP32-C3:

   ```
   python -m esptool --chip esp32c3 --port COM4 write-flash 0x0 release/ChiplessLRS-C3-full.bin
   ```

3. Open a serial terminal on the same port, with newline line endings, and enter your binding phrase.
   The USB joystick has a new port number:

   ```
   ELRSPHRASE your binding phrase
   ```

   The board answers `OK`. Switch on your transmitter: the LED should light up within about 20 seconds.

To update later without losing your binding, flash only the app:
`write-flash 0x10000 release/ChiplessLRS-app.bin`, or `ChiplessLRS-joystick-app.bin` for the USB joystick
and `ChiplessLRS-C3-app.bin` for the ESP32-C3. The two ESP32-S3 versions can replace each other this way.

esptool can't restart a board that runs the USB joystick firmware. Send it the serial command
`BOOTLOADER` first, or hold the B (BOOT) button while plugging it in. It then has another port number.

| Serial command | What it does |
| --- | --- |
| `ELRSPHRASE <phrase>` | Store the binding phrase |
| `ELRSUID?` | Is a binding stored? |
| `ELRSUID CLEAR` | Forget the binding |
| `ELRSTLM ON`, `ELRSTLM OFF`, `ELRSTLM?` | ESP32-C3 only: send telemetry to the radio, on by default |
| `BOOTLOADER` | USB joystick only: restart, ready for flashing |
| `ELRSOUT?` | Answers `ELRSOUT JOYSTICK` on the USB joystick, `ERR command` on the others |

## Build it yourself

Install [ESP-IDF 6.2](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/),
then in `esp-sdr-main`, for the ESP32-S3 with servo PWM:

```
idf.py -DIDF_TARGET=esp32s3 "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.iqb" build
```

Flash `build/esp_sdr.bin` to 0x10000 as above. The second defaults file turns on the PSRAM that
the receiver needs.

For the ESP32-S3 as a USB joystick:

```
idf.py -B build-joystick -DSDKCONFIG=build-joystick/sdkconfig -DIDF_TARGET=esp32s3 "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.iqb;sdkconfig.defaults.joystick" build
```

Flash `build-joystick/esp_sdr.bin` to 0x10000.

For the ESP32-C3:

```
idf.py -B build-c3 -DSDKCONFIG=build-c3/sdkconfig -DIDF_TARGET=esp32c3 build
```

Flash `build-c3/esp_sdr.bin` to 0x10000. The released images of this fork were built
with ESP-IDF 6.1.1 (GCC 15.2). Their bootloader and partition table are those of the original release.

<details>
<summary>SHA-256 of the images</summary>

```
6b4ca824d832eb5f4df825b40272d8deb1ffec39931710a06defb099144c5648  ChiplessLRS-joystick-full.bin
6633565ec97787f541e82b70ccb1b6f785014a7a5a8431df8d718d5a9ad43011  ChiplessLRS-joystick-app.bin
32c7fcd54f9f2e8e12875f6b22f4ecf5b91c06edb5843c0b64620792a09e880e  ChiplessLRS-full.bin
6670c85641c8e1d0b6c776eebc8abd7e11f7e94c880f8dfa2b287ceb376817b8  ChiplessLRS-app.bin
dced9e9fb13a017e32b43d39e989afdf234c741b04bb0778518682aec8cc61e6  ChiplessLRS-C3-full.bin
7453e451a0399ea65b1e4e5324f5817a4899cdcd214fc41f809c1b92951a30ab  ChiplessLRS-C3-app.bin
b0aac73e99674fa29ca8e73e65267ca94f5e78094e3c3725e6aec245d51193f3  ChiplessLRS-boot.bin
7f87c8866046fee9ff45e6bbf67c6afa0a3eaaacbcf838a7f852970e66f161f9  ChiplessLRS-C3-boot.bin
```

The two `boot` files are the first 36 KB of the full images, the bootloader and partition table. The web
flasher writes them with an update.
</details>

## Check the link code against ExpressLRS

[host-test-elrs4/](host-test-elrs4/) compares `elrs_link.c` with the ExpressLRS sources on a computer, without a board.
It needs a C and a C++ compiler and an ExpressLRS checkout:

```
git clone --branch 4.1.0 --depth 1 https://github.com/ExpressLRS/ExpressLRS.git
sh host-test-elrs4/run.sh ExpressLRS
```

It ends with the number of checks and failures, `1798647 checks, 0 failures` for 4.1.0 and 4.2.0-RC1.
Compared are the packet CRC, the hop sequence, the channels in Wide and Hybrid, the sync packet, the link
statistics packet, and messages in both directions against ExpressLRS's own sender and receiver, also with
lost packets. The LoRa decoders, the timing and the CRSF output are not part of it.

## Reading a radio with an ESP32-C3

[esp32c3-reader/](esp32c3-reader/) shows a radio's sticks, switches and raw packets live on a computer.
It is a bench tool, separate from the receivers described here.

## Repository

| Folder | Contents |
| --- | --- |
| [esp-sdr-main/](esp-sdr-main/) | Firmware source; the receivers are in `main/targets/esp32s3/` and `main/targets/esp32c3/` |
| [release/](release/) | Firmware images |
| [web/](web/) | Browser flasher, published to GitHub Pages; preview it with `python web/serve.py` |
| [host-test-elrs4/](host-test-elrs4/) | Check of the link code against the ExpressLRS sources, on a computer |
| [esp32c3-reader/](esp32c3-reader/) | Live radio reader with raw packets and a simulated drone, for a computer with an ESP32-C3. Tested with a LiteRadio 3 |

## Credits

Built on [ESP-SDR](https://espargos.net/espsdr/) by ESPARGOS, which turns the ESP32's Wi-Fi
receiver into a software-defined radio. The protocol follows the
[ExpressLRS](https://github.com/ExpressLRS/ExpressLRS) 4.1.0 source, and the LoRa coding tables
were checked against [gr-lora_sdr](https://github.com/tapparelj/gr-lora_sdr). The USB joystick uses
[TinyUSB](https://github.com/hathach/tinyusb) (MIT license). The ESP32-C3 receiver
records with the two-bank method of the [ESP32-C3 reader](esp32c3-reader/) by misaelzapata, and its
transmitter follows the register use of [esp32-iq-tx](https://github.com/whstudio123/esp32-iq-tx).
ChiplessLRS is not affiliated with the ExpressLRS project.

Developed with help from ChatGPT Codex and Claude.

## License

GPL-3.0, see [LICENSE](LICENSE). ESP-SDR is licensed under the GPL-3.0,
and ChiplessLRS is a modified version of it, changed in December 2026, under the same license.
This fork changed it for ExpressLRS 4.x on 28 December 2026.
