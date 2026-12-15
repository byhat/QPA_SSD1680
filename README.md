# QPA_SSD1680

Two components in one repository:

- **`src/`** — a Qt 6 QPA platform plugin (`qpassd1680`) that renders Qt
  applications on a 2.13" e-paper display (250x122, black and white,
  Waveshare Pico ePaper 2.13, SSD1680 family, variants V2/V3/V4);
- **`lib/`** — a small display driver library with no Qt dependency that
  can be used on its own to initialize the panel, draw an image with a
  full or partial refresh and put the panel to sleep.

Developed and tested on **Orange Pi Zero 3** (H618, official Orange Pi
image based on Ubuntu 24.04, kernel `6.1.31-sun50iw9`, Qt 6.4.2,
WiringOP). SPI stays on plain system calls (`spidev` ioctls); the DC and
RST lines and the BUSY input go through **WiringPi/WiringOP**. No OpenGL.

What makes it different from an LCD plugin:

- only two colours: every frame is converted to black and white by a
  brightness threshold (no dithering);
- a full refresh takes about 2.4 s and flashes the screen, a partial
  refresh takes about 0.6 s; while the panel is busy the application is
  not blocked;
- a frame that did not change after the threshold is not sent to the
  panel at all;
- by default partial refreshes are used and a full one is done after
  every 10 of them, so ghosts do not accumulate.

## Repository layout

```
QPA_SSD1680/
├── lib/                    display driver library (no Qt dependency)
│   ├── hal/                SpidevBus (spidev), WiringGpioLine, WiringGpioInput (WiringPi/WiringOP)
│   ├── display/            EpdImage: threshold, frame compare, packing;
│   │                       Ssd1680Driver: initialize, display, sleep
│   └── example/            ssd1680-example: test pattern, counter, deep sleep
├── scripts/setup-permissions.sh  udev rules + input group
├── src/                    QPA plugin "qpassd1680"
│   ├── Plugin/             plugin entry point + metadata.json
│   ├── Platform/           Integration, Screen, Window, Cursor, BackingStore,
│   │                       FramePresenter, RefreshPolicy
│   ├── Input/              MouseDevice, KeyboardDevice: evdev input
│   └── Config/             JSON / environment configuration
├── config/qpa_ssd1680.json default configuration for Orange Pi Zero 3
└── qml-app/                QML demo (clock, counter, text input, invert, second window)
```

## Wiring (Orange Pi Zero 3, Waveshare Pico ePaper 2.13)

![Orange Pi Zero 3 with the Pico ePaper 2.13 display](docs/real.jpg)

Jumpers on the module: **BS = 0** selects the SPI interface; **VSYS**
means the module is powered from 5 V, not from the 3.3 V pin.

| Module pin            | Board pin        | Signal                    | SoC pin   |
|-----------------------|------------------|---------------------------|-----------|
| VCC (VSYS), pin 39    | 2 or 4           | 5 V                       | -         |
| GND (any)             | 6, 9, 14, 20, 25 | ground                    | -         |
| DIN, pin 15 (GP11)    | 19               | SPI1 MOSI                 | PH7       |
| CLK, pin 14 (GP10)    | 23               | SPI1 SCLK                 | PH6       |
| CS, pin 12 (GP9)      | 24               | SPI1 CS1 (hardware CS)    | PH9       |
| DC, pin 11 (GP8)      | 22               | data/command              | PC7       |
| RST, pin 16 (GP12)    | 18               | reset                     | PC14      |
| BUSY, pin 17 (GP13)   | 16               | busy (input)              | PC15      |

"Module pin" is the contact number in the 40-pin header of the module's
driver board (it repeats the Raspberry Pi Pico header). "Board pin" is
the physical header pin of the Orange Pi Zero 3 — these are the numbers
used in the configuration.

### SPI overlay

The chip-select is driven by the SPI controller itself: pin 24 (PH9) is
the CS1 line of SPI1. Enable it with the `spi1-cs1-spidev` overlay, which
creates `/dev/spidev1.1`:

    sudo nano /boot/orangepiEnv.txt    # overlays=spi1-cs1-spidev (keep the other overlays)
    sudo reboot
    ls -l /dev/spidev1.1
    gpio readall                       # pins 19, 21, 23, 24 in ALT4, pin 24 = CE.1

If the hardware chip-select misbehaves on your board, move the CS wire
to pin 26 (PC10) and set `"gpio": { "cs": 26 }` in the configuration: the
driver then toggles CS with a plain GPIO line around every transfer.

## GPIO lines: WiringPi / WiringOP

GPIO is driven through WiringPi (Raspberry Pi) or WiringOP (Orange Pi)
with **physical header pin numbers** (`wiringPiSetupPhys()`) — the
number of the pin you wired the display to.

Use physical numbers only: the GPIO-column numbering of at least one
WiringOP build (Zero 3) is broken and silently drives wrong pins.

On the official Orange Pi image WiringOP is already installed
(`wiringPi.h` in `/usr/include`, `libwiringPi.so` in `/usr/lib`). On
other boards build and `make install` the WiringPi fork for your SoC.

Note: WiringPi/WiringOP writes GPIO registers directly — on Orange Pi
boards that goes through `/dev/mem`, so applications there run with
`sudo`. On Raspberry Pi the `gpiomem` device allows running without
root (the permissions script opens it).

## Requirements

For the display library alone (`lib/`) nothing beyond a C++17 compiler,
CMake and WiringPi/WiringOP is needed.

On the target board, for the plugin and the demo:

    sudo apt install build-essential cmake \
        qt6-base-dev qt6-base-private-dev qt6-base-dev-tools

For the QML demo additionally:

    sudo apt install qt6-declarative-dev \
        qml6-module-qtqml qml6-module-qtqml-workerscript \
        qml6-module-qtquick qml6-module-qtquick-window

The two `qml6-module-qtqml*` packages are required by any Qt Quick
application on this image: without them QML loading fails with
`module "QtQml.WorkerScript" is not installed`. The demo uses only the
base `QtQuick` module; if your own application imports `QtQuick.Controls`,
install `qml6-module-qtquick-controls` and `qml6-module-qtquick-templates`
as well (not exercised by this project).

## Build

Build everything (library + example + plugin + QML demo) on the board:

    cmake -B build -S .
    cmake --build build -j$(nproc)

Outputs:

- `build/lib/example/ssd1680-example` — standalone library demo
- `build/src/libqpassd1680.so` — the QPA plugin
- `build/qml-app/qml-ssd1680` — the QML demo

### Building only the display library

The library has no Qt dependency and builds on its own — useful for
plain C++ projects that just want to draw on the panel:

    cmake -B build-lib -S lib
    cmake --build build-lib -j$(nproc)

Output: `build-lib/example/ssd1680-example`.

## Install the plugin

For distro-packaged Qt the plugin must go into the system platforms
directory; `--prefix /usr` is required (the default `/usr/local` prefix
is not scanned by Qt):

    sudo cmake --install build --prefix /usr

This installs:

- `/usr/lib/<arch>/qt6/plugins/platforms/libqpassd1680.so`
- `/usr/share/qpa_ssd1680/qpa_ssd1680.json` — default configuration
- `/usr/bin/qml-ssd1680` and `/usr/share/qpa_ssd1680/Main.qml` — the demo

Alternatively skip installation and point Qt at the build directory:

    export QT_QPA_PLATFORM_PLUGIN_PATH=$PWD/build/src

## Running applications

After installing the plugin run once as root:

    sudo sh scripts/setup-permissions.sh

It installs a udev rule that opens `/dev/spidev*` and `/dev/gpiomem`
and adds your user to the `input` group for the mouse and keyboard
(takes effect after the next login).

GPIO itself goes through WiringPi/WiringOP: on boards with `gpiomem`
(Raspberry Pi) applications then run without root; on Orange Pi the
library needs `/dev/mem`, so run the application with `sudo`:

    sudo env QT_QPA_PLATFORM=qpassd1680 ./your-app

Widgets and raster windows work out of the box. Qt Quick (QML) needs
the software renderer because the plugin provides no OpenGL context:

    sudo env QT_QPA_PLATFORM=qpassd1680 QT_QUICK_BACKEND=software ./your-qml-app

Every refresh is logged as a debug message:

    sudo env QT_QPA_PLATFORM=qpassd1680 QT_QUICK_BACKEND=software \
        QT_FORCE_STDERR_LOGGING=1 ./your-qml-app
    qpassd1680: refresh: частичный, 190 из 30500 пикселей, 616 мс

When the application exits, the panel is put into deep sleep and the
last frame stays on the screen (disable with `"sleepOnExit": false`).

### QML demo

    sudo env QT_QPA_PLATFORM=qpassd1680 QT_QUICK_BACKEND=software qml-ssd1680
    # from the build tree, without installing:
    sudo env QT_QPA_PLATFORM=qpassd1680 QT_QUICK_BACKEND=software \
        QT_QPA_PLATFORM_PLUGIN_PATH=$PWD/build/src ./build/qml-app/qml-ssd1680

The demo is a 250x122 black-and-white scene (122x250 in portrait
rotations): a clock, a button with a click counter, an invert button,
a text input and a button that opens a second window. The clock tick is
a partial refresh, the inversion changes the whole screen and is a full
refresh. `QPA_SSD1680_DEMO_QUIT_MS=<ms>` makes the demo quit by itself
(useful for scripted runs).

## Using the display library directly

Without any Qt, link against the `ssd1680` static library (or just add
the files of `lib/hal` and `lib/display` to your project):

```cpp
#include "EpdImage.hpp"
#include "Ssd1680Driver.hpp"
#include "SpidevBus.hpp"
#include "WiringGpioInput.hpp"
#include "WiringGpioLine.hpp"

SpidevBus bus("/dev/spidev1.1");       // SPI1, hardware CS1 (pin 24)
WiringGpioLine dataCommand(22);        // PC7
WiringGpioLine reset(18);              // PC14
WiringGpioInput busy(16);              // PC15

Ssd1680Driver::Config config{Ssd1680Driver::Variant::V4, 4'000'000, 15'000};
Ssd1680Driver driver(bus, dataCommand, reset, busy, config);
driver.initialize();                   // reset, init, white screen

// image: one bit per pixel, 1 = white; 250x122 for rotation 90 and 270,
// 122x250 for rotation 0 and 180
const int stride = monoStride(250);
std::vector<std::uint8_t> mono(static_cast<std::size_t>(stride) * 122, 0);
std::vector<std::uint8_t> ram(EpdRam::kSize, 0);
fillMono(mono.data(), stride, 250, 122, true);
setMonoPixel(mono.data(), stride, 10, 10, false);
packToRam(mono.data(), stride, 90, ram.data());
driver.display(ram.data(), Ssd1680Driver::Update::Full);     // about 2 s
driver.display(ram.data(), Ssd1680Driver::Update::Partial);  // about 0.3 s
driver.sleep();
```

`display()` blocks until the panel is ready again, but never longer
than `busyTimeoutMs`; on timeout, as on any SPI error, it throws
`std::runtime_error`/`std::system_error`. A full refresh re-initializes
the panel and can be called at any moment, including after a series of
partial refreshes.

`lib/example/main.cpp` is a complete runnable demo — a hardware check:

    sudo ./ssd1680-example [v2|v3|v4] [0|90|180|270]

It clears the screen, draws a test pattern (frame, square, checkerboard,
arrow) with a full refresh, then counts from 1 to 10 with partial
refreshes and puts the panel to sleep. The time of every step is
printed; if every step finishes almost instantly, the panel does not
answer on BUSY. By default the variant is V4 and the rotation is 90.

| Variant | Status |
|---------|--------|
| V4 | verified on hardware (full refresh 2.4 s, partial 0.6 s) |
| V3 | command sequences and waveform tables are byte-identical to the vendor code; not verified on hardware |
| V2 | same: not verified on hardware |

## Configuration

The plugin looks for a JSON file in this order (first existing wins):

1. path from `$QPA_SSD1680_CONFIG`
2. `./qpa_ssd1680.json` in the working directory
3. `/etc/qpa_ssd1680.json` and `/usr/local/etc/qpa_ssd1680.json`
4. `/usr/local/share/qpa_ssd1680/qpa_ssd1680.json`, then
   `/usr/share/qpa_ssd1680/qpa_ssd1680.json` (the latter is installed by
   `cmake --install --prefix /usr`)
5. built-in defaults (Orange Pi Zero 3)

A missing, unreadable or broken file is not an error: the plugin logs a
warning and uses the built-in values. A value outside its allowed range
is replaced by the default with a warning.

```json
{
    "spi":   { "device": "/dev/spidev1.1", "speed": 4000000 },
    "gpio":  { "dc": 22, "rst": 18, "busy": 16 },
    "panel": { "variant": "v4", "rotation": 90, "threshold": 128,
               "busyTimeoutMs": 15000,
               "refresh": { "mode": "auto", "fullRefreshAfter": 10,
                            "fullRefreshArea": 0.5 },
               "sleepOnExit": true },
    "fonts": { "dir": "/usr/share/fonts/truetype/dejavu" },
    "mouse": { "enabled": true, "showCursor": true, "device": "auto" },
    "keyboard": { "enabled": true, "device": "auto" }
}
```

| Key | Default | Effect |
|-----|---------|--------|
| `spi.device` | `/dev/spidev1.1` | spidev device |
| `spi.speed` | `4000000` | SPI clock, Hz |
| `gpio.cs` | not set | physical pin of a GPIO chip-select; without the key CS is driven by the SPI controller |
| `gpio.dc` | `22` | data/command line |
| `gpio.rst` | `18` | reset line |
| `gpio.busy` | `16` | busy input |
| `panel.variant` | `v4` | `v2`, `v3` or `v4`; anything else gives `v4` and a warning |
| `panel.rotation` | `90` | `0`, `90`, `180` or `270`; anything else gives `90` and a warning. 90 and 270: screen 250x122, 0 and 180: 122x250 |
| `panel.threshold` | `128` | brightness threshold 0..255: darker pixels become black |
| `panel.busyTimeoutMs` | `15000` | longest wait for the panel, ms; must be above 0 |
| `panel.refresh.mode` | `auto` | `auto` (partial with periodic full) or `full` (every change is a full refresh) |
| `panel.refresh.fullRefreshAfter` | `10` | number of partial refreshes in a row before a full one |
| `panel.refresh.fullRefreshArea` | `0.5` | fraction of changed pixels that forces a full refresh, 0..1 |
| `panel.sleepOnExit` | `true` | put the panel into deep sleep when the application exits |
| `fonts.dir` | `/usr/share/fonts/truetype/dejavu` | directory with TrueType fonts; empty string selects fontconfig |
| `mouse.enabled` | `true` | `false` disables the mouse: no device is opened, no events are delivered |
| `mouse.showCursor` | `true` | `false` hides the software cursor; clicks keep working |
| `mouse.device` | `auto` | explicit evdev node, e.g. `/dev/input/event3` |
| `keyboard.enabled` | `true` | `false` disables the keyboard |
| `keyboard.device` | `auto` | explicit evdev node |

Environment variables override JSON (handy for quick experiments):

| Variable | Effect |
|----------|--------|
| `QPA_SSD1680_CONFIG` | path to the configuration file |
| `QT_SPI_DEV` | spidev device path |
| `QT_SPI_SPEED` | SPI clock, Hz |
| `QT_SPI_GPIO_CS` | chip-select pin (switches CS to a GPIO line) |
| `QT_SPI_GPIO_DC` | data/command pin |
| `QT_SPI_GPIO_RST` | reset pin |
| `QT_SPI_GPIO_BUSY` | busy pin |
| `QT_MOUSE_DEV` | mouse evdev device, e.g. `/dev/input/event3` |
| `QPA_SSD1680_FRAME_DUMP` | write every frame sent to the panel into this PBM file (diagnostics) |

The effective configuration is logged at start:

    qpassd1680: config: /dev/spidev1.1 @ 4000000 Гц, DC 22, RST 18, BUSY 16, аппаратный CS, V4, поворот 90, порог 128

## Mouse input

A USB mouse works out of the box: the plugin reads it directly from
evdev (`/dev/input/event*`), delivers left/right/middle clicks and the
wheel to the application like any other QPA plugin, and draws a software
cursor on top of each frame (the panel has no hardware overlay). The
cursor tip is clamped to the screen bounds. Reading `/dev/input`
requires root — the same `sudo` the display already needs.

On e-paper the cursor does not glide: every move is a partial refresh of
about 0.6 s, and a series of moves ends with a flashing full refresh
after `fullRefreshAfter` partial ones.

The mouse device is autodetected (first evdev node with "mouse" in its
name); pin it explicitly via `QT_MOUSE_DEV` or the JSON `mouse.device`.
Without a mouse the plugin keeps working, and the cursor stays hidden
until the first mouse event. Only `ArrowCursor` and `BlankCursor` shapes
are honored.

## Keyboard input

A USB keyboard works the same way: the plugin reads it from evdev and
delivers key presses/releases (with Shift/Ctrl/Alt/Meta modifiers, Caps
Lock and autorepeat) via `QWindowSystemInterface::handleKeyEvent`,
exactly like other QPA plugins. The US layout is generated internally.
The device is autodetected (name with "keyboard", or a node that has
KEY_Q/KEY_SPACE and no BTN_LEFT) or set with `keyboard.device` in the
JSON configuration.

## Troubleshooting

- **Nothing changes on the screen, but the log shows refreshes**: the
  panel variant most likely does not match (the wrong profile drives
  the controller with someone else's waveform table). Set
  `panel.variant` to `v3` or `v2` in the configuration — no rebuild
  needed. The panel of this project works with V4.
- **The log says `init failed: Ssd1680Driver: панель не освободила BUSY
  за 15000 мс`**: the panel never released BUSY. Check the BUSY wire
  (module pin 17 to board pin 16) and `gpio.busy`. An unconnected pin on
  the Orange Pi Zero 3 reads high, which looks exactly like this. The
  application keeps running without output; nothing is drawn.
- **Screen stays blank or garbled while refreshes are logged**: the
  hardware chip-select is misbehaving. Move the CS wire from pin 24 to
  pin 26 and set `"gpio": { "cs": 26 }`.
- **Artifacts or ghosts in SPI traffic**: drop the clock to 1 MHz with
  `"spi": { "speed": 1000000 }` (4000 bytes then take 32 ms more).
- **Thin text disappears or looks ragged**: antialiased gray edges fall
  on different sides of the threshold. Raise `panel.threshold` (more
  pixels become black) or use bold fonts.
- **To see what is really sent to the panel**: run with
  `QPA_SSD1680_FRAME_DUMP=/tmp/frame.pbm`. The file is a 122x250 PBM in
  the memory orientation of the panel, updated on every refresh.
- **No Qt logs on the console**: add `QT_FORCE_STDERR_LOGGING=1`.
- **Plugin not found**: `QT_QPA_PLATFORM_PLUGIN_PATH` must point to the
  directory that contains `libqpassd1680.so` directly.
- **QML shows `module "QtQml.WorkerScript" is not installed`**: install
  `qml6-module-qtqml qml6-module-qtqml-workerscript`.
- **QML shows "This plugin does not support createPlatformOpenGLContext"**:
  `QT_QUICK_BACKEND=software` is missing.
- **Mouse does not move / no clicks**: run as root (`/dev/input/event*`
  are root-only), check the device picked in the log
  (`qpassd1680: mouse: ...`), try `QT_MOUSE_DEV=/dev/input/eventN`.
- **Text is missing**: check that `fonts.dir` exists or set it to an
  empty string to use fontconfig.

## Limitations

- Black and white only, no dithering: gray areas become either black or
  white depending on `panel.threshold`.
- A full refresh flashes and takes about 2.4 s. In the `auto` mode it
  happens after every `fullRefreshAfter` partial refreshes and whenever
  a large part of the screen changes; both thresholds are configurable.
- Unchanged frames are not sent; a static interface costs nothing.
- Raster rendering only, no OpenGL, no vsync.
- Mouse and keyboard only: no touch input. Keyboard text is US-layout only.
- Every window is stretched to the full screen.
- The rotation is chosen by `panel.rotation` at start; the screen size
  follows it — 250x122 for 90 and 270, 122x250 for 0 and 180.

## Hardware notes baked into the library

These behaviors are part of `lib/` and were verified on the target:

- Chip-select is driven by the SPI controller (PH9, `/dev/spidev1.1`);
  every transfer is one bus transaction. With `gpio.cs` the driver
  toggles the line around each transfer the same way.
- Data is written in blocks of up to 1024 bytes; the panel accepts a
  chip-select toggle between blocks (the vendor code toggles it on every
  byte).
- BUSY is polled every 10 ms with a limit of `busyTimeoutMs`; a timeout
  is an exception, never an endless wait.
- A full refresh re-initializes the panel and writes both RAM planes,
  so it is always safe after a series of partial refreshes.
- Command sequences and waveform tables of V2, V3 and V4 are taken from
  the Waveshare demo code (`Pico_ePaper_Code`) without changes.
- WiringPi/WiringOP writes the GPIO registers directly; no kernel line
  requests are involved.

## What was verified and how

- **Panel**: the module of this project works with the V4 profile
  (full refresh 2.4 s with the waveform table from OTP, partial 0.6 s).
  V2 and V3 were checked only against the vendor code, not on hardware.
- **Picture**: what is sent to the panel was checked through frame dumps
  (`QPA_SSD1680_FRAME_DUMP`) for all four rotations, not by looking at
  the glass. Which rotation is "right side up" in your enclosure is
  yours to choose with `panel.rotation`.
- **Input**: checked with virtual uinput mouse and keyboard; no physical
  USB mouse or keyboard was attached.
- **BUSY timeout**: checked with a driven GPIO pin instead of a real
  3.3 V on the BUSY input.
