# pico-freertos-shellkit

Firmware project based on **Raspberry Pi Pico SDK** + **FreeRTOS**, currently targeting:

- **Raspberry Pi Pico 2 W** (4MB Flash)
- **Waveshare RP2350B Plus W** (16MB Flash, supports FreeRTOS SMP dual-core build)

This repo includes:

- **littlefs**: board-specific Flash layout with a dedicated filesystem partition and a “preserve FS data” workflow
- **Letter Shell**: local USB shell + optional **Telnet remote shell**
- **Permissions**: destructive/config commands restricted to root
- **Unified output routing**: command output and background diagnostics are routed to USB/Telnet per policy (no cross-channel mixing)

Chinese version: `README_zh.md`.

---

## Key features

### 1) Flash partitioning + littlefs preservation (P3: never auto-format)

- **Model**: `APP` (application) + `FS_META` (64KB metadata area) + `FS` (littlefs data area at the tail of Flash)
- **Board defaults**:
  - pico2w: Flash 4MB, FS=tail 2MB, FS_META=64KB
  - ws_rp2350b_plus_w: Flash 16MB, FS=tail 10MB, FS_META=64KB
- **Policy P3**: **never auto-call `lfs_format()` at boot**
  - If mount fails, the system asks you to run `fs_format` manually (root-only + `--yes` safety guard)

Flash layout is described by `boards/flash_layout_*.json`. Build generates `flash_layout.h` and performs a post-link bounds check.

### 2) Telnet remote shell (resource-first option C)

- **Default port**: 2323 (configurable and persisted in `wifi_sys.cfg`)
- **Single session**: only one active connection at a time
- **Root takeover**: when a session already exists, a new connection can log in as root within a **10s window** to take over
- **Idle timeout**: default 10 minutes (defined as “no input and no output”)

> Note: Telnet is plaintext and intended for development / trusted networks.

### 3) Shell command permissions

- Query / non-destructive commands: `USER`
- Destructive / configuration commands (e.g. `fs_format`, user management, reboot, telnet config): `ROOT`

### 4) Unified output routing (avoid Telnet/USB cross-talk)

The project separates two types of output and provides wrappers:

- **Command output**: echoed only to the *current session* (USB or Telnet)
  - APIs: `out_shell_printf()` / `out_shell_write()`
- **Background logs/diagnostics**: policy C
  - If Telnet is **logged in**: route to Telnet only
  - Otherwise: route to USB only
  - APIs: `out_log_printf()` / `out_log_write()`

---

## Hardware requirements

- **Host PC**: Windows 10/11 x64 (recommended), or Linux/macOS with CMake + ARM GCC
- **USB**: a data-capable USB cable (USB CDC serial + UF2 drag-and-drop)
- **Target board**: Pico 2 W *or* Waveshare RP2350B Plus W
- **Optional network**: Wi‑Fi AP/router + PC on same LAN (for Telnet testing)

## Quick start (Windows recommended)

### 1) Prerequisites

- **CMake**
- **Ninja**
- **ARM GCC** (GNU Arm Embedded Toolchain)
- (Optional) a native C/C++ toolchain for host tools (e.g. picotool-related steps)
- **Python 3** (used by `scripts/gen_flash_layout.py`)

> If CMake cannot find the ARM toolchain, set `PICO_TOOLCHAIN_PATH`.

### 2) Third-party dependencies

This repo expects SDK/RTOS under `third_party/`:

- `third_party/pico-sdk`
- `third_party/FreeRTOS-Kernel` (for RP2350, use the Raspberry Pi maintained fork)

### 3) Build

Run the interactive script:

```bat
.\build.bat
```

Then select:

- `[1] pico2w`
- `[2] ws_rp2350b_plus_w` (single-core / dual-core)

Output directories:

- `build-pico2w/`
- `build-ws/`
- `build-ws-dual/`

### Moving the project folder (important)

If you move/rename the project directory, the build still works as long as you:

- keep third-party paths valid (see `third_party/` below), or set environment variables
- delete old build folders (`build-*`) and reconfigure

Recommended after moving:

```powershell
Remove-Item -Recurse -Force .\build-pico2w, .\build-ws, .\build-ws-dual -ErrorAction SilentlyContinue
.\build.bat
```

If you do **not** vendor dependencies under `third_party/`, set:

- `PICO_SDK_PATH` (points to pico-sdk)
- `FREERTOS_KERNEL_PATH` (points to Raspberry Pi fork of FreeRTOS-Kernel for RP2350)

---

## Usage

### 1) USB shell

Connect USB CDC and enter Letter Shell.

Common commands:

- `ps`: task list
- `cpu`: runtime stats (requires enabling relevant FreeRTOS config)
- `fs_info` / `ls` / `cat <path>`: littlefs
- `users`: account list (includes permission bits and password presence)

### 2) Telnet shell

1. Ensure the device is online (Wi‑Fi connected and has an IP)
2. Log in as root and enable/configure Telnet:

```sh
telnet_enable 1
telnet_port 2323
```

3. Connect from PC:

```bash
telnet <device_ip> 2323
```

Status:

```sh
telnet_status
```

## Flashing (programming the board)

You can flash either by **UF2 drag-and-drop** or by **picotool**.

### Option A: UF2 drag-and-drop (easy)

1. Put the board into BOOTSEL mode
   - Pico 2 W: hold **BOOTSEL** while plugging USB
   - RP2350B Plus W: use the board’s BOOT/BOOTSEL procedure
2. A mass storage drive (RPI-RP2) appears
3. Copy the generated `.uf2` file from the build folder to the drive

> The `.uf2` file name is produced by Pico SDK in the selected `build-*` directory.

### Option B: picotool (scriptable)

In BOOTSEL mode, run:

```powershell
picotool load -f path\to\your_firmware.uf2
picotool reboot
```

---

## Persistent configuration

`wifi_sys.cfg` is persisted on-device (stored in littlefs), including:

- Wi‑Fi auto-connect options
- Diagnostics enable/level
- Telnet: `telnet_enable` / `telnet_port` / `telnet_idle_timeout_sec` / `telnet_takeover_window_sec`

---

## Repository layout (brief)

- `src/app/`: entry and task orchestration (`main.c`)
- `src/adapters/cli/`: Letter Shell tables, USB/UART transport, CLI adapters
- `src/services/fs/`: littlefs, Flash partitions, metadata
- `src/services/auth/`: accounts and permissions
- `src/services/remote_shell/`: Telnet remote shell
- `src/services/out/`: output routing wrappers (shell / log)
- `boards/`: board configs and Flash layout JSON
- `docs/`: requirements / design / archive docs

---

## Documentation index

- Flash layout and littlefs preservation:
  - `docs/flash-layout-littlefs-preserve-需求与归档.md`
  - `docs/design-flash-layout-littlefs-preserve-开发包与实现设计.md`
- Telnet shell:
  - `docs/telnet-shell-需求与归档.md`
  - `docs/design-telnet-shell-开发包与实现设计.md`
- Command addition guideline:
  - `docs/CMD命令新增规范.md`

---

## License

### Repository code

Except `third_party/`, this repository’s own code is licensed under **BSD-3-Clause**. See `LICENSE`.

### Third-party components (selected)

Components under `third_party/` follow their upstream licenses (see the LICENSE files in each directory), for example:

- `third_party/pico-sdk`: see `third_party/pico-sdk/LICENSE.TXT`
- `third_party/FreeRTOS-Kernel`: see `third_party/FreeRTOS-Kernel/LICENSE.md`
- `third_party/littlefs`: BSD-3-Clause (see SPDX headers / upstream)
- `third_party/letter-shell`: see `third_party/letter-shell/LICENSE`
- `third_party/picotool-cache/picotool-src`: see `third_party/picotool-cache/picotool-src/LICENSE.TXT`

