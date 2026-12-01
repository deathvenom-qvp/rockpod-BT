**Support this Bluetooth fork:** <a href="https://www.buymeacoffee.com/deathvenom_qvp"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me A Coffee" height="41" width="174"></a>

<p align="center">
  <img src="screenshots/hero-image.jpeg" alt="Rockpod Hero Image" width="600">
  <h1 align="center">Rockpod</h1>
  <p align="center">
    Custom Rockbox firmware for iPod Classic and iPod Video.<br>
    MFi digital audio, Cover Flow, dynamic colors.
  </p>
  <p align="center">
    <a href="https://github.com/nuxcodes/rockpod/releases/latest"><img src="https://img.shields.io/github/v/release/nuxcodes/rockpod?style=flat-square&color=blue" alt="Latest Release"></a>
    <br/>
    <a href='https://ko-fi.com/B0B61UR8ZH' target='_blank'><img height='36' style='border:0px;height:36px;' src='https://storage.ko-fi.com/cdn/kofi5.png?v=6' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a>
  </p>
</p>

---

## About This Fork: USB-C + Bluetooth for iPod Classic and iPod Video

> **Status: early development, not yet run on hardware.** The firmware side builds for the 6G/7G only, and none of it has been tested against a real FSC-BT1035 yet. The 5G/5.5G serial shim is still planned. Everything after this section describes upstream [Rockpod](https://github.com/nuxcodes/rockpod) and still applies.

This fork adds firmware support for a hardware mod. The mod replaces the iPod's 30-pin dock connector with a custom board that carries a USB-C port and a built-in Bluetooth audio transmitter.

### Target iPods

| Model                    | Rockbox target | Notes                                                                 |
| ------------------------ | -------------- | --------------------------------------------------------------------- |
| iPod Classic 7G          | `ipod6g`       | Primary development target                                            |
| iPod Classic 6G / 6.5G   | `ipod6g`       | Same build and chips as 7G; board fit in thick/thin cases to confirm  |
| iPod Video 5G / 5.5G     | `ipodvideo`    | Serial shim not written yet; plastic front allows better antenna range |

The board solders onto the original 30-pin pads. USB, power, audio and control all come from those pads, so there is no other soldering to the logic board. That keeps the install simple and reversible.

### What works in the firmware today (6G/7G)

- **Dock serial for the module.** `HAVE_BT1035` in [`ipod6g.h`](firmware/export/config/ipod6g.h) runs the dock UART at a fixed 115200 8N1 and hands every byte to the Bluetooth driver. Serial iAP accessories on the 30-pin no longer work in this build, and iAP output is never sent to the module. iAP over USB (MFi digital audio) is unaffected. *Settings → General Settings → System → Serial Bitrate* is hidden because it no longer does anything.
- **Bluetooth menu** at *Settings → Bluetooth* ([`apps/menus/bluetooth_menu.c`](apps/menus/bluetooth_menu.c)):
  - **Bluetooth** (on/off) switches pad 18, which powers the module. It is the old *Accessory Power Supply* setting under a new name, and it keeps its config name, so existing settings files still work. While it is off, the dock UART is closed so the iPod's TX line sits low and cannot feed the unpowered module, and the other items are hidden.
  - **Status line:** *Not Connected*, *Connecting...* or *Connected: name (codec)*. It updates live from the module's `+A2DPSTAT` events, and is refreshed (`AT+A2DPSTAT`, `AT+A2DPENC`) when you open the menu or select the line.
  - **Pair New Device** scans (`AT+SCAN=1`) and lists devices as they are found. Pick one to pair and connect (`AT+A2DPCONN=<MAC>`). Any current connection is dropped first, since the module streams to one device at a time. The scan stops when the module sends `+SCAN=E`, after 30 seconds, or when you leave the list.
  - **Paired Devices** lists the module's paired devices (`AT+PLIST`). Pick one to connect, or hold Select on one to forget it (`AT+PLIST=<MAC>`).
  - **Disconnect** (`AT+DSCA`) and **Forget All Devices** (`AT+PLIST=0`, asks first).
- **Driver.** [`apps/bt1035.c`](apps/bt1035.c) sends Feasycom's AT commands and parses the replies and events. It selects the line input (`AT+AUXCFG=1`) every time headphones connect, because the module defaults to USB input.
- **Volume.** When the headphones' AVRCP link comes up, the driver tries `AT+ABSVOL`, which sets the headphones' own volume (0–127, the whole Rockbox range). If the module answers OK, the click wheel drives the headphones and the iPod's line out stays at 0 dB. If it answers ERROR or not at all, or there is no AVRCP link, the line out carries the volume instead: it follows the Rockbox volume in 1 dB steps, capped at 0 dB so it can't clip the module's input. The line out stays in charge until the module has said OK, so a failed attempt can never make the audio jump louder. Each new link tries `AT+ABSVOL` again. Volume buttons on the headphones (`+CTVOLUP` / `+CTVOLDN`) move the Rockbox volume.
- **Bench-test screen** at *System → Debug (Keep Out!) → Debug BT1035*, for the raw module state. It shows power, firmware version, address, name, A2DP and AVRCP state, the connected device, codec, line-in gain and which path carries the volume (headphones or line out). It can scan, list paired devices, connect to one, reconnect the last one, disconnect, forget all, select line-in, step the line-in gain (`AT+MICGAIN=+/-`) and reboot the module.

### Hardware

| 30-pin pad   | Signal               | Goes to                               |
| ------------ | -------------------- | ------------------------------------- |
| 23, 25, 27   | USB VBUS, D−, D+     | USB-C receptacle (charging + sync)    |
| 18           | 3.3V accessory power | Bluetooth module supply               |
| 12 / 13      | Serial TX / RX       | Bluetooth module UART RX / TX         |
| 3 / 4        | Line out R / L       | Bluetooth module analog input         |
| 2            | Audio ground         | Bluetooth module audio reference      |
| 1, 15, 16, 29, 30 | Ground          | Board ground                          |

- **Current design (v0.4):** two boards joined by an 8-way ribbon. A dock board solders to the iPod and carries the USB-C socket. A module board carries the Feasycom FSC-BT1035 (Qualcomm QCC3056, 26.9 × 13 mm, aptX) with its built-in antenna. Both are routed in the EasyEDA Pro project `rockpod-bt-board-v0.4`, and are made as one piece that snaps in two. v0.3 is the same layout with the smaller FSC-BT1046.
- **Line input:** a divider cuts the iPod's line level to about a fifth (−14 dB) before the module. If Bluetooth audio is too quiet or distorts, adjust the module's gain with `AT+MICGAIN` before changing the resistors.
- **Module commands:** AT commands over the serial pair, at 115200 8N1, each ending in CR LF, from Feasycom's [FSC-BT1035 programming guide](https://document.feasycom.com/docs/audio/BT1035_EN/latest/BT1035_programming_user_guide.html) and their [QCC module command set](https://document.feasycom.com/docs/audio/BTAUD_QCC_EN/latest/user-guide.html).
- **In this repo:** [`hardware/pcb`](hardware/pcb) is the earlier one-piece v0.1 draft in KiCad (FSC-BT1046), [`hardware/BOM.csv`](hardware/BOM.csv) is its parts list, and [`hardware/DESIGN.md`](hardware/DESIGN.md) has the attach and audio design notes it was drawn from. The v0.4 boards and parts list live only in EasyEDA for now.
- **30-pin reference CAD:** [`hardware/reference/ipod-30pin`](hardware/reference/ipod-30pin) has the receptacle's footprint and symbol for Eagle and KiCad, from SparkFun's library. Still to be checked against a real logic board.
- **USB-C:** 5.1 kΩ pull-downs on CC1/CC2 so USB-C chargers supply power. Data stays USB 2.0.
- **No pairing button.** Pairing is done from the iPod, in *Settings → Bluetooth → Pair New Device*.

**To verify on real hardware:**
- The current limit of the 3.3V accessory supply on each power chip.
- That the pad positions match across generations.
- How much room there is behind the connector in each case.

### Bench checks for the firmware

- Line-in is selected again on every A2DP connection. Check that this doesn't drop or restart the stream.
- With the volume at the Rockbox default (−25 dB), check the Bluetooth level, then set `AT+MICGAIN` so loud tracks don't distort at 0 dB.
- Connect headphones and read the *Volume* line on the bench-test screen. Feasycom's FSC-BT1035 guide doesn't list `AT+ABSVOL`, and says the module has no AVRCP controller role, so expect *line out (ABSVOL refused)*. If it says *headphones*, turn the click wheel and check the headphones really follow it. A module that answers OK but does nothing would leave the click wheel with no effect on Bluetooth volume.
- In *Pair New Device* and *Paired Devices*, check that the lists end on their own. The menu expects `+SCAN=E` and `+PLIST=E`, and MAC addresses as 12 hex digits with no colons. Without the end marker, the list says *Searching...* for 30 seconds (3 for paired devices).
- Check that holding Select on a paired device and forgetting it removes it. The guide lists `AT+PLIST=` with either an index or a MAC, and the menu sends the MAC.
- Check that the status line names the headphones after the module reconnects them by itself at power-on. The name comes from `+A2DPDEV`; if the module doesn't send it, the line says just *Connected* until you connect from the menu.
- Check that the module reports `+A2DPSTAT` changes by itself. Connecting from the menu waits for them, and gives up after 20 seconds.
- Check which number the module reports while streaming. The FSC-BT1035 guide says `+A2DPSTAT=4` is streaming and `5` is paused, and the QCC guide has them the other way round.

### Planned firmware changes

- **5G/5.5G serial shim** in `uart-pp.c`, matching the 6G/7G one. The driver is already in the app layer, so it serves both targets.
- **Line out follows Bluetooth.** Line out is powered on automatically while Bluetooth is on. Today it follows *Settings → General Settings → System → Line Out*, which must stay on.
- **Later:** use headphone buttons (AVRCP play, pause, next, previous) to control Rockbox playback.

### Roadmap: hardware first

The priority is one board that drops into every supported iPod.

1. **Measure.** Pad positions, and the room behind the connector, on a 5G, 6G and 7G logic board and case. Design to the tightest one, the thin 7G.
2. **Confirm the module.** Ask Feasycom whether the FSC-BT1035 firmware shipping now has `AT+ABSVOL`, `+CTVOLUP` and `+CTVOLDN`, whether SYS_CTRL may stay high, and which level on PIO44 marks a line input as present.
3. **Bench test.** Drive the module from a USB-to-serial adapter: scan, pair, connect, line-in audio and volume.
4. **Measure pad 18 under load.** On each iPod, check the 3.3V accessory supply holds up while the module pairs and streams.
5. **Prototype the board** and test the fit, the USB-C charging and sync, and the antenna range inside each case.
6. **Firmware.** Run the bench checks above on the 6G/7G, then write the 5G/5.5G shim.

---

Rockpod is a [Rockbox](https://www.rockbox.org) fork for iPod Classic (6th/7th gen, 2007–2014) and iPod Video (5th/5.5th gen, 2005–2006). It adds MFi digital audio output, a rewritten Cover Flow, dynamic album art colors, and SSD-aware power management.

Rockpod supports both HDD and iFlash-modded units. Both iPod models share the same 320x240 display and get the same UI features — Cover Flow, dynamic colors, themes, and rendering improvements. Hardware-specific features like SSD power management and MFi digital audio are iPod Classic only for now. It's a drop-in replacement for the official Rockbox firmware, with no reformatting or data loss.

---

## Features

### Digital Audio Output
> Supported on iPod Classic 6G/7G

Rockpod is the first open source firmware to support digital audio output over the iPod's dock connector. It handles the full Apple iAP authentication handshake, negotiates sample rate with the accessory, and sends bit-perfect PCM over USB, bypassing the iPod's internal DAC. The entire Rockbox DSP chain (EQ, crossfeed, replaygain) is preserved in the output path.

This works with any MFi iPod dock connector accessory — DACs, speakers, docks, car stereos, and other digital audio accessories built for the iPod.

- **Full iAP/IDPS authentication** — certificate exchange, challenge-response, FID token negotiation, Digital Audio Lingo activation
- **3 MB TX ring buffer** — absorbs codec decode bursts and compensates for I2S/USB clock drift (~44,117 Hz vs 44,100 Hz)
- **Double-buffered ISO IN** — DMA re-arm decoupled from audio pull for glitch-free streaming on docks with HID polling
- **Glitch-free transitions** — fade-in on play, fade-out on pause/underflow, buffer flush between tracks
- **Full DSP chain preserved** — EQ, crossfeed, replaygain, stereo width all apply before the USB stream
- **HP amps auto-mute** — CS42L55 headphone amplifiers power down during USB streaming
- **USB-C compatible** — digital audio output also works with USB-C connector mods

None of this existed in Rockbox before. It required building a new protocol stack from scratch: USB Audio Class 1.0 source mode, Apple's iAP/IDPS authentication (certificate exchange, challenge-response, FID token negotiation), a custom iAP-over-USB-HID transport layer, and Digital Audio Lingo to activate streaming.

<details>
<summary><strong>Compatible devices</strong></summary>

Any iPod dock connector accessory that uses Digital Audio Lingo (0x0A) should work. The OPPO HA-2SE is the primary tested device. DACs, speakers, docks, and car stereos that accept digital audio from an iPod are all expected to be compatible.

**DACs**

- OPPO HA-2 / HA-2SE
- Sony PHA-1 / PHA-1A
- Sony PHA-2 / PHA-2A
- Onkyo DAC-HA200
- Denon DA-10
- JDS Labs C5D
- Fostex HP-P1
- Cypher Labs AlgoRhythm Solo / Solo -dB

**Speakers / Docks** — MFi-certified speakers and docks that use digital audio (not analog line-out) over the dock connector should also work.

</details>

<details>
<summary><strong>Under the hood: signal flow</strong></summary>

```
iPod connects via dock USB
    │
    ├─ USB enumeration: Config 2 = UAC1 source + iAP HID (Apple VID/PID 0x05AC:0x1261)
    │
    ├─ iAP authentication over USB HID:
    │     StartIDPS → SetFIDTokenValues → EndIDPS
    │     → MFi certificate exchange → challenge-response
    │
    ├─ Digital Audio Lingo activation:
    │     GetAccSampleRateCaps → TrackNewAudioAttributes @ 44.1 kHz
    │
    ├─ Accessory selects alt-setting on source streaming interface
    │
    └─ Audio path:
          Codec → DSP (EQ, crossfeed, replaygain)
            → PCM mixer → buffer hook → TX ring buffer
              → double-buffered ISO IN → MFi accessory
```

The iAP HID transport handles multi-report fragmentation for large payloads (128-byte RSA signatures span multiple HID reports, reassembled via link control bytes). Transaction IDs are tracked and echoed for all post-IDPS commands.

Key files:

- `firmware/usbstack/usb_audio.c` — source mode streaming engine
- `firmware/usbstack/usb_iap_hid.c` — iAP-over-USB-HID transport (new)
- `firmware/usbstack/usb_core.c` — dual USB configuration
- `apps/iap/iap-lingo0.c` — IDPS protocol, Digital Audio Lingo
</details>

---

### Cover Flow

Stock PictureFlow shows 3 slides, uses hardcoded colors, and is buried in the plugins menu. Rockpod rewrites the renderer to match Apple's Cover Flow — 7 visible slides w/ uniform tilt angle, custom theme integration, status bar toggle, faster transitions — and promotes it to a top-level menu entry.

<!-- TODO: Add before/after screenshot — stock PictureFlow vs Rockpod Cover Flow -->

|                     Cover Flow                     |                        Full-screen mode                         |
| :------------------------------------------------: | :-------------------------------------------------------------: |
| <img src="screenshots/cover-flow.png" width="280"> | <img src="screenshots/cover-flow-no-statusbar.png" width="280"> |
|                   Status bar on                    |                     Status bar toggled off                      |

|                          Track list                          |                      Display settings                       |
| :----------------------------------------------------------: | :---------------------------------------------------------: |
| <img src="screenshots/cover-flow-tracklist.png" width="280"> | <img src="screenshots/cover-flow-settings.png" width="280"> |
|             Title only — no track number prefix              |                Slide tuck, crossfade, speed                 |

- **Theme-aware colors** — slide edges and backgrounds fade toward your theme's background color, not hardcoded black
- **Status bar support** — integrates with the SBS status bar, showing "Cover Flow" in the title bar. Can be toggled off for full-screen mode
- **7 visible slides w/ parallel slide rendering** — matching Apple's Cover Flow projection
- **Configurable transition speed** — scroll and transition speeds are adjustable in display settings
- **Text crossfade** — album and artist text fades smoothly between slides instead of snapping
- **100-slot slide cache** (up from 64), Bayer-ordered dithering, 1-second background polling in SSD mode
- **Track list** shows title only — no "1.03 -" disc/track number prefixes
- **No startup delay** — the 2-second "Loading..." splash is eliminated under SSD mode

---

### Dynamic Colors

The UI automatically extracts dominant and accent colors from the currently playing album art and applies them across all skinnable screens — menus, status bar, and now playing. Colors fade smoothly over 500 ms when the track changes.

|                                                          |                                                          |
| :------------------------------------------------------: | :------------------------------------------------------: |
| <img src="screenshots/themify2-1.png" width="280">       | <img src="screenshots/themify2-2.png" width="280">       |
| <img src="screenshots/themify2-4.png" width="280">       | <img src="screenshots/themify2-3.png" width="280">       |

- **Album art color extraction** — dominant and accent colors pulled from the current track's artwork
- **Full theme color coverage** — foreground, background, selector bar, selector text, selector gradient, and list separators all adapt
- **Smooth transitions** — 500 ms fade between color palettes on track change
- **Contrast enforcement** — accent colors are pushed brighter or darker if insufficient contrast against the dominant color
- **On by default** — can be toggled off under Theme Settings

---

### Storage Mode
> Supported on iPod Classic 6G/7G

Rockpod works with both stock HDDs and iFlash SSD mods. HDD behavior is unchanged from stock Rockbox. When an SSD is detected, Rockpod switches to a lighter sleep strategy — faster wake times, lower idle power draw, and no unnecessary spin-up delays.

| Storage Mode                                         |
| :--------------------------------------------------- |
| <img src="screenshots/storage-mode.png" width="280"> |
| Auto-detect, or manually select HDD / SSD            |

- **Auto-detection** via ATA IDENTIFY heuristics (rotation rate, form factor, TRIM support, CFA compliance)
- **Two-phase idle sleep** — clock-gate after 7 seconds (near-instant wake), then cut AUTOLDO after 30 seconds with backlight off
- **Instant wake from clock-gate** — no bus reset, no re-identify (<5 ms)
- **Pre-wake on backlight** — storage wakes when the screen turns on, ready before you navigate
- **HDD features bypassed** — APM and AAM skipped for SSDs
- **Plugin splash skipped** — no "Loading..." screen when load times are negligible

<details>
<summary><strong>Under the hood: sleep states</strong></summary>

| State           | What happens                                  | Wake time |
| --------------- | --------------------------------------------- | --------- |
| **Active**      | Normal operation                              | —         |
| **Clock-gated** | ATA clock off, flash powered, GPIOs held      | <5 ms     |
| **Deep sleep**  | AUTOLDO cut, GPIOs tri-stated, controller off | ~330 ms   |

Stock HDD behavior: full power-down + re-init at ~530 ms.

Key file: `firmware/target/arm/s5l8702/ipod6g/storage_ata-6g.c`

</details>

---

### Power Management
> Supported on iPod Classic 6G/7G

- **I2S clock gating** — bus clock gated when no audio is playing
- **Codec idle power-down** — CS42L55 enters PDN_CODEC on idle, pop-free resume (master mute → power-down → 200 us settle → unmute)
- **Smart charger detection** — LTC4066 `!CHRG` pin sampled with backlight-gated timing and 500 ms settle to distinguish real chargers from weak USB sources like MFi accessories
- **Charge gate** — GPIO C1 blocks battery charging when USB can't deliver 500 mA, preventing accessory battery drain
- **Auto-poweroff with USB** — device shuts down after idle timeout even with non-charging USB connected (stock blocks poweroff indefinitely on any USB)
- **iAP idle tick** — polling drops from 10 Hz to 1 Hz after auth, saving ~9 CPU wakeups/sec

<details>
<summary><strong>Under the hood: LTC4066 charge control</strong></summary>

| GPIO      | Function          | Rockpod behavior                       |
| --------- | ----------------- | -------------------------------------- |
| B6 (HPWR) | USB current limit | LOW = 100 mA, HIGH = 500 mA            |
| B7 (SUSP) | USB suspend       | Prevents any USB power draw            |
| C1        | Charge disable    | HIGH blocks charging from weak sources |

When connected to an MFi accessory without a power bank, C1 goes HIGH during backlight-off to block trickle drain. On backlight-on, C1 goes LOW to sample `!CHRG` — if charging is detected, it stays LOW.

Key files: `firmware/target/arm/s5l8702/ipod6g/power-6g.c`, `powermgmt-6g.c`

</details>

---

### Menu

All standard Rockbox menu items are available.

|                     Main menu                     |                    Database track list                     |
| :-----------------------------------------------: | :--------------------------------------------------------: |
| <img src="screenshots/main-menu.png" width="280"> | <img src="screenshots/database-tracklist.png" width="280"> |
|       Full menu available, shown customized        |         Title only — no disc/track number clutter          |

---

### Improved UI Rendering

- **Scroll-to-start flash eliminated** — custom themes with scrolling text in the main menu would flash or flicker when the scroll position reset to the start. Rockpod fixes the viewport rendering order to prevent this, making themed menus render cleanly without visual artifacts.
- **Track name cleanup** — strips the "01 " numeric prefix that iTunes sync adds to filenames, so tracks display by their actual title across Cover Flow, Database, and WPS

---

### Bundled Themes

The repo includes third-party themes under `themes/`:

- **adwaitapod_dark_simplified** — modified with swapped play/pause button icons. Original by [Dook](https://github.com/D0-0K/adwaitapod) (CC-BY-SA). Theme zip available in the [v2.0 release](https://github.com/nuxcodes/rockpod/releases/tag/v2.0).
- **Themify 2** — modified with corrected menu text centering. Original by [Dook](https://github.com/D0-0K/themify).

---

## Supported Models

| Feature                   | iPod Classic (6G/7G)  | iPod Video (5G/5.5G) |
| ------------------------- | --------------------- | -------------------- |
| **MFi digital audio**     | Yes                   | Planned              |
| **Cover Flow**            | Yes                   | Yes                  |
| **Dynamic Colors**        | Yes                   | Yes                  |
| **UI improvements**       | Yes                   | Yes                  |
| **Themes**                | Yes (320x240)         | Yes (320x240)        |
| **SSD power management**  | Yes                   | No                   |
| **Advanced power mgmt**   | Yes                   | No                   |

## At a Glance

|                         | Stock Rockbox                           | Rockpod                                        |
| ----------------------- | --------------------------------------- | ---------------------------------------------- |
| **MFi digital audio**   | Not supported                           | DACs, speakers, docks — Classic only           |
| **Dynamic colors**      | Not supported                           | Album art color extraction with smooth fades   |
| **Cover Flow**          | 3 slides, no status bar, 70-degree tilt | 7 slides, status bar, parallel projection      |
| **SSD idle**            | Full power-down, ~530 ms wake           | Clock-gate, <5 ms wake — Classic only          |
| **Codec power**         | Always on                               | Auto power-down on idle — Classic only         |
| **USB power**           | Charges from any USB source             | Smart charge gating — Classic only             |
| **Auto-poweroff + USB** | Blocked indefinitely                    | Works for non-charging accessories — Classic only |

---

## Installation

> **Prerequisite:** Your iPod must already have the Rockbox bootloader installed. See the [Rockbox installation guide](https://www.rockbox.org/wiki/RockboxUtility) if needed.

1. Download the correct zip from [Releases](https://github.com/nuxcodes/rockpod/releases/latest):
   - `rockbox-ipod6g.zip` for iPod Classic (6G/7G)
   - `rockbox-ipodvideo-5g.zip` for iPod Video (5G/5.5G)
2. Connect your iPod in disk mode
3. Extract the zip to the root of the iPod (creates/updates `.rockbox`)
4. Eject and reboot

PictureFlow rebuilds its album art cache on first launch after upgrade. This is automatic.

---

## Building from Source

```bash
# iPod Classic 6G (default, clean build)
./build-hw.sh

# iPod Video 5G (clean build)
./build-hw.sh 5g

# Incremental rebuild
cd build-hw-ipod6g && make -j$(sysctl -n hw.ncpu) && make zip
cd build-hw-ipodvideo && make -j$(sysctl -n hw.ncpu) && make zip

# Simulator (6G)
./build-sim.sh
cd build-sim && ./rockboxui
```

`build-hw.sh` accepts `ipod6g` / `6g` (default) or `ipodvideo` / `5g`. Output goes to `build-hw-<target>/`. Cross-compiler toolchains: `tools/rockboxdev.sh`.

---

## Roadmap

**iPod Video 5G/5.5G MFi digital audio.** Master supports serial iAP and analog line-out on iPod Video, but does not advertise Digital Audio because its USB audio transport is not enabled. The experimental USB work remains on the separate `ipod5g-mfi-usb` branch.

**Generic USB audio support via host mode.** The current support uses USB device mode — the accessory is the host and the iPod authenticates as an Apple audio source. This only works with iPod MFi accessories. The next step is USB host mode, where the iPod becomes the host and sends audio to any class-compliant UAC device — standard USB-C DAC dongles via a dock-to-OTG adapter. The S5L8702's DWC OTG controller supports host mode in hardware; the work is in the host stack and UAC class driver.

---

## Known Limitations

- **iPod MFi accessories only** — generic UAC sinks not yet supported (see Roadmap)
- **16-bit PCM, 44.1 / 48 kHz** — USB Audio Class 1.0 ceiling
- **iPod Classic and iPod Video only** — untested on other Rockbox targets
- **No USB DAC (sink) mode** — USB audio config is repurposed for digital audio output
- **Rockbox bootloader required** — needs an existing Rockbox installation

---

## Credits

Built on the work of the [Rockbox](https://www.rockbox.org/) project and its contributors.

- **Themes:** adwaitapod_dark_simplified and Themify 2 by [Dook](https://github.com/D0-0K) (CC-BY-SA)
- **MFi reference:** [ipod-gadget](https://github.com/oandrew/ipod-gadget) descriptor layout, [rockbox-mojyack](https://github.com/mojyack/rockbox) iPod 5G iAP implementation, Apple MFi Accessory Firmware Specification
- **This fork:** based on [Rockpod](https://github.com/nuxcodes/rockpod) by [nuxcodes](https://github.com/nuxcodes). Everything except the USB-C + Bluetooth mod support is their work.
- **Bluetooth module:** AT command set from Feasycom's FSC-BT1035 programming guide.

## License

[GNU General Public License v2.0](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
