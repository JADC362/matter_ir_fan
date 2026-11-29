# matter_ir_fan

Matter support for an IR-controlled fan, built on an **M5Stack Atom Lite** (ESP32-PICO). The Atom joins Wi-Fi, exposes itself as a Matter fan to any controller (Alexa, Apple Home, Google Home, Home Assistant), and translates each state change into presses of the fan's original IR remote.

The repo is a single PlatformIO project with one environment per firmware:

| Env | Source | Purpose |
|---|---|---|
| `fan` | `src/fan/` | Matter node: Fan + Swing endpoints, sends IR codes through the Atom's built-in IR LED. |
| `ir-sniffer` | `src/ir_sniffer/` | Reads the original remote with a VS1838B receiver and dumps each code to serial. |

Shared pin map: `include/atom_lite_pins.h`.

## Requirements

- VS Code with the PlatformIO IDE extension (handles toolchain, framework and libraries)
- M5Stack Atom Lite + USB-C data cable
- VS1838B IR receiver (sniffer only): `OUT → G33`, `GND → G`, `VCC → 3V3`
- 2.4 GHz Wi-Fi network
- A Matter controller (Echo, HomePod/Apple TV, Nest Hub, Home Assistant…)

## Fan Matter node

### Flashing

#### Environment variables

Wi-Fi credentials are injected at build time from `.env` (git-ignored) by `scripts/load_env.py`:

```sh
cp .env.example .env
```

```ini
WIFI_SSID="your-ssid"
WIFI_PASSWORD="your-password"
```

IR codes live in `src/fan/commands.h`. Entries with `captured = false` are logged but not sent.

#### Flash and configure

1. Select the `env:fan` environment.
2. First time only (or after flashing another env): **Erase Flash**, since the env uses the `matter.csv` partition table.
3. **Upload**, then **Monitor**.
4. The serial log prints a manual pairing code and a QR code URL. Open the URL and add the device from your controller's app (*Add device → Matter*). The board is uncertified, so accept the warning.

LED: red = connecting to Wi-Fi, blue = waiting for commissioning, green = commissioned.
Hold the Atom button for 5 s to decommission (it reboots and can be paired again).

### Usage

```mermaid
flowchart LR
    User(["Voice / App"]) --> Ctrl["Matter controller<br/>(Alexa, Apple Home, …)"]
    Ctrl -- "Matter over Wi-Fi" --> Fan
    Ctrl -- "Matter over Wi-Fi" --> Swing

    subgraph Atom["M5Stack Atom Lite"]
        Fan["Endpoint 1: Fan<br/>On/Off · Mode Off/Low/Med/High · Speed %"]
        Swing["Endpoint 2: Fan Swing<br/>On/Off"]
        Queue["Event queue<br/>(Matter task → loop)"]
        Model["State model<br/>desired vs. actual"]
        IR["IR LED (G12)"]
        Fan --> Queue
        Swing --> Queue
        Queue --> Model
        Model -- "next press every 400 ms" --> IR
    end

    IR -- "Power · Speed · Rotation" --> Device(["Fan"])
```

- Speed %: 1–33 = low, 34–66 = medium, 67–100 = high. 0% or mode Off = off.
- The remote only has relative buttons (toggle / next), so the Atom tracks the fan state itself, starting from *off, low, swing off*. Using the original remote desynchronizes it.

## IR Sniffer

### Flashing

Select `env:ir-sniffer`, then **Upload** and **Monitor**.

### Usage

1. Press the Atom button: the LED turns green and the receiver listens for 2 s.
2. Press one button on the remote, aimed at the VS1838B. The LED turns blue when a frame is captured.
3. Each frame is printed with protocol, code, bit count and the raw timings (`rawData[]`).
4. Copy the values into `src/fan/commands.h`:
   - Known protocol: set `protocol`, `code`, `bits`, `captured = true`.
   - `UNKNOWN`: paste `rawData[]` as a `constexpr` array and reference it via `raw` / `rawLen`.

Repeat a few times per button to make sure the code is stable.
