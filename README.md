<div align="center">
  <img src="assets/logo.webp" alt="Hoarder Aerospace ChiplessLRS animated logo" width="640" />

  <p><strong>An ExpressLRS receiver with no radio chip</strong></p>
  <p>An ESP32 receives ExpressLRS 2.4 GHz packets with its own Wi-Fi radio.<br>The XIAO ESP32-S3 is a USB joystick for simulators or drives six servos, the ESP32-C3 SuperMini feeds a flight controller.</p>

  <p>
    <a href="https://www.youtube.com/@hoardersam10"><img src="https://img.shields.io/badge/YouTube-Channel-FF0000?logo=youtube&amp;logoColor=white" alt="YouTube channel" /></a>
    <img src="https://img.shields.io/badge/chip-ESP32--S3%20%7C%20ESP32--C3-111111" alt="ESP32-S3 and ESP32-C3" />
    <img src="https://img.shields.io/badge/input-ELRS%204.x-6f42c1" alt="ELRS 4.x" />
    <img src="https://img.shields.io/badge/output-USB%20joystick%20%7C%20PWM%20%7C%20CRSF-orange" alt="USB joystick, PWM and CRSF" />
  </p>

  <p>
    <img src="assets/banner.jpg" alt="A standard ExpressLRS receiver with two chips next to ChiplessLRS on a XIAO ESP32-S3 with one chip" width="100%" />
  </p>

  <p><strong>The only hardware you need:</strong> <a href="https://link.amazon/B0fY0fiEX">Seeed Studio XIAO ESP32-S3 on Amazon</a>, or an <a href="https://tinyurl.com/C3superminii">ESP32-C3 SuperMini</a> board</p>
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
| Output | Channels 1 to 6 as 50 Hz servo PWM | CRSF to a flight controller, all 12 channels | USB game controller with all 12 channels, for FPV simulators |
| Signal loss | Servos go to the failsafe positions below | CRSF channels stop, so the flight controller applies its failsafe | After a second the sticks go to the middle, throttle and switches low |
| Telemetry to the radio | None, it only receives | Link quality, signal strength and SNR | None, it only receives |
| Telemetry ratio it was tested with | 1:2 | 1:64 | 1:64 |

CRSF output for the ESP32-S3 is planned.

**Transmitter settings:** ExpressLRS 4.x, 2.4 GHz, 250 Hz packet rate, Wide switch mode, and the
telemetry ratio from the table.

This is a fork of [HoarderSam/ChiplessLRS](https://github.com/HoarderSam/ChiplessLRS) for ExpressLRS 4.x.
For a transmitter with 3.x use the original: the two versions can't talk to each other.

**Do not fly with it yet.** On the bench the ESP32-C3 receives an ExpressLRS 4.1.0 transmitter, with 94 to
98% of the packets in the last tests, and its menu works. Not tested: CRSF into a flight controller, range,
signal loss, and both ESP32-S3 versions on a real board. Those were only compared with the ExpressLRS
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

### ESP32-C3: settings in the ExpressLRS menu

With the receiver connected, open the ExpressLRS menu on the radio, then Other Devices, ChiplessLRS C3.
Changes apply at once and are kept. While channel 5 is armed they are refused.

| Entry | Options (default in bold) | What it does |
| --- | --- | --- |
| Telemetry | Often, **Normal**, Rare | How often the receiver answers. Each answer costs a stick update |
| TLM Power | **Normal**, -5 dB, -10 dB | Transmit power of the receiver. The effect has not been measured |
| LED | Off, **On** | Light the LED while connected |
| CH15/16 | Fixed, **LQ+RSSI** | Channels 15 and 16 in the middle, or link quality and signal strength |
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
4a9c4c62648c8bf8e3ac3e97d6f2f80800c6ec66de7bccd4021dc65289653d3c  ChiplessLRS-joystick-full.bin
6dd5470a85f2d9f830670ee1a6ad3c1c54d2cdfa17d2d1b4f107bdbfc52b0867  ChiplessLRS-joystick-app.bin
d349cb6572804788835cc5afd8f05e1ffb6be2182ad35ab2e11d3a0876c05cc2  ChiplessLRS-full.bin
a290e34c690fd67ec6855d1c3ced8ce4ecadda3c2c77a5685cec84c1a890b498  ChiplessLRS-app.bin
471da4039f1cc0da98ebc47e98d8bc8fd5d1791378cd3ba468e96171d8463074  ChiplessLRS-C3-full.bin
69c2c873cecd7ae1490456fcf8a2feda7a9f8cf61c7d38d2cd476708581c6f57  ChiplessLRS-C3-app.bin
b0aac73e99674fa29ca8e73e65267ca94f5e78094e3c3725e6aec245d51193f3  ChiplessLRS-boot.bin
7f87c8866046fee9ff45e6bbf67c6afa0a3eaaacbcf838a7f852970e66f161f9  ChiplessLRS-C3-boot.bin
```

The two `boot` files are the first 36 KB of the full images, the bootloader and partition table. The web
flasher writes them with an update.
</details>

## Reading a radio with an ESP32-C3

[![ESP32-C3 reader receiving a LiteRadio 3](esp32c3-reader/docs/demo.webp)](esp32c3-reader/)

[esp32c3-reader/](esp32c3-reader/) shows a radio's sticks, switches and raw packets live on a computer.
It is a bench tool, separate from the receivers described here.

## Repository

| Folder | Contents |
| --- | --- |
| [esp-sdr-main/](esp-sdr-main/) | Firmware source; the receivers are in `main/targets/esp32s3/` and `main/targets/esp32c3/` |
| [release/](release/) | Firmware images |
| [web/](web/) | Browser flasher, published to GitHub Pages; preview it with `python web/serve.py` |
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

As an Amazon Associate I earn from qualifying purchases.

## License

GPL-3.0, see [LICENSE](LICENSE). ESP-SDR is licensed under the GPL-3.0,
and ChiplessLRS is a modified version of it, changed in December 2026, under the same license.
This fork changed it for ExpressLRS 4.x on 28 December 2026.
