# Tegeler Raummaschine Headless Host (`v1.0.5`)

Headless VST3 host and web-based remote control for **Tegeler Raummaschine**, running on a fanless **Shuttle DS77U** (Debian) with sample-synced **JACK** audio over USB (`hw:USB24049365`) and an **iPad 2 (iOS 9.3.5 Safari)** touch UI.

## Architecture

- **`HeadlessMain.cpp` / `CMakeLists.txt`**: Minimal JUCE-based headless VST3 audio host (`raummaschine-headless`) with a built-in lightweight HTTP server on port `8080`.
- **`index.html`**: Single-file ES5 / WebKit-compatible touch UI tailored for iPad 2 landscape (`1024×768`) with full-height faders, `0 dB` magnetic detent (`norm = 0.6674`) on `IN`/`OUT`, old-school LED segment meters, preset `SAVE`/`DEL`, buffer switcher, and `KILL DRY`.
- **`run.sh` / `set_buf.sh` / `raummaschine.service`**: Systemd service (`raummaschine.service`) managing `jackd`, ALSA/JACK port routing, and dynamic buffer size switching (`16`–`128` samples at `48 kHz`).

## HTTP API Endpoints (`:8080`)

| Endpoint | Description |
| :--- | :--- |
| `GET /` | Serves `index.html` web GUI |
| `GET /api/state` | Returns current program, preset list, parameters (`id`, `name`, `norm`, `text`), CPU load, sample rate, and buffer size |
| `GET /api/meters` | Returns real-time peak levels (`inL`, `inR`, `outL`, `outR`) and `cpu` |
| `GET /api/param?id=<id>&val=<0..1>` | Sets normalized parameter value (`0`=IN, `1`=PDLY, `2`=SIZE, `3`=DENS, `4`=DCAY, `5`=MIX, `6`=OUT, `7`=KILL DRY) |
| `GET /api/program?idx=<idx>` | Loads preset by index |
| `GET /api/save?name=<name>` | Saves current state as `<name>.rmpreset` |
| `GET /api/delete?idx=<idx>` | Deletes preset by index |
| `GET /api/buf?sz=<16|32|64|128>` | Updates JACK buffer size |
| `GET /api/reboot` | Reboots the host |

## Build & Deploy (Shuttle DS77U)

Compile in RAM disk (`/tmp/build_rm`) to preserve internal flash storage:

```bash
mkdir -p /tmp/build_rm && cd /tmp/build_rm
cmake /home/rasmus/raummaschine && cmake --build . -j4
strip -s /tmp/build_rm/raummaschine-headless_artefacts/raummaschine-headless -o /tmp/rm_strip
chmod +x /tmp/rm_strip && mv -f /tmp/rm_strip /home/rasmus/raummaschine/raummaschine-headless
rm -rf /tmp/build_rm
sudo systemctl restart raummaschine.service
```
