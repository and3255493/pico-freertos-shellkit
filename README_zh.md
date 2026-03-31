# pico-freertos-shellkit（中文说明）

这是一个基于 **Raspberry Pi Pico SDK** + **FreeRTOS** 的固件工程，当前主要面向：

- **Raspberry Pi Pico 2 W**（4MB Flash）
- **Waveshare RP2350B Plus W**（16MB Flash，支持 FreeRTOS SMP 双核配置）

工程内集成了：

- **littlefs**：按板级 Flash 布局划分独立分区，并支持“保留文件系统数据”的策略
- **Letter Shell**：本地 USB Shell + 可选 **Telnet 远程 Shell**
- **权限系统**：危险/破坏性命令限制为 root 用户
- **统一输出路由**：命令输出与后台诊断输出按策略路由到 USB/Telnet，避免串台

> 英文版见 `README.md`。

---

## 关键特性

### 1) Flash 分区 + littlefs 保留（P3：永不自动格式化）

- **分区模型**：`APP`（应用） + `FS_META`（64KB 元数据区） + `FS`（littlefs 数据区，位于 Flash 尾部）
- **板级默认**：
  - pico2w：Flash 4MB，FS=尾部 2MB，FS_META=64KB
  - ws_rp2350b_plus_w：Flash 16MB，FS=尾部 10MB，FS_META=64KB
- **策略 P3**：启动时 **绝不自动 `lfs_format()`**  
  - mount 失败时提示用户手动执行 `fs_format`（root-only + `--yes` 保护）

Flash 布局由 `boards/flash_layout_*.json` 描述，构建时生成 `flash_layout.h` 并在链接后进行越界检查。

### 2) Telnet 远程 Shell（资源优先的方案 C）

- **默认端口**：2323（可配置并持久化到 `wifi_sys.cfg`）
- **单连接**：仅允许一个活跃会话
- **root 接管**：当已有会话存在时，新连接可在 **10 秒窗口**内以 root 登录并接管
- **idle timeout**：默认 10 分钟（定义为“无输入且无输出”）

> 说明：Telnet 明文传输，适用于开发/内网环境。

### 3) Shell 命令权限

- 普通查询类命令：`USER`
- 破坏性/配置类命令（如 `fs_format`、用户管理、重启、telnet 配置等）：`ROOT`

### 4) 统一输出路由（避免 Telnet/USB 串台）

工程区分两类输出，并提供统一封装：

- **命令输出**：只回显到“当前会话”（USB 或 Telnet）  
  - 接口：`out_shell_printf()` / `out_shell_write()`
- **后台日志/诊断输出**：遵循策略 C  
  - Telnet **已登录**：只发 Telnet  
  - 否则：只发 USB  
  - 接口：`out_log_printf()` / `out_log_write()`

---

## 编译/烧录需要的硬件环境

- **主机**：Windows 10/11 x64（推荐）；Linux/macOS 也可（需 CMake + ARM GCC）
- **USB**：支持数据传输的 USB 线（USB CDC 串口 + UF2 拖拽烧录）
- **目标板**：Pico 2 W 或 Waveshare RP2350B Plus W
- **可选网络**：同一局域网的 Wi‑Fi 路由器/AP（用于 Telnet 测试）

## 快速开始（Windows 推荐）

### 1) 准备依赖

- **CMake**
- **Ninja**
- **ARM GCC**（GNU Arm Embedded Toolchain）
- （可选）本机 C/C++ 编译器：用于构建 host 工具（如 picotool 相关）
- **Python 3**（用于 `scripts/gen_flash_layout.py`）

> 若 CMake 找不到 ARM 工具链，可设置 `PICO_TOOLCHAIN_PATH`。

### 2) 拉取/准备第三方

本仓库默认把 SDK/RTOS 放在 `third_party/`：

- `third_party/pico-sdk`
- `third_party/FreeRTOS-Kernel`（RP2350 需 Raspberry Pi 维护的 fork）

### 3) 构建

直接运行交互式脚本：

```bat
.\build.bat
```

按提示选择：

- `[1] pico2w`
- `[2] ws_rp2350b_plus_w`（可选 single-core / dual-core）

输出目录示例：

- `build-pico2w/`
- `build-ws/`
- `build-ws-dual/`

### 移动项目目录后如何继续编译（重要）

移动/重命名工程目录后，只要满足以下条件，仍可正常编译：

- `third_party/` 依赖路径仍然有效，或通过环境变量指定依赖位置
- 删除旧的构建目录（`build-*`）并重新配置

推荐做法（移动后执行一次）：

```powershell
Remove-Item -Recurse -Force .\build-pico2w, .\build-ws, .\build-ws-dual -ErrorAction SilentlyContinue
.\build.bat
```

如果你 **不** 把依赖放在 `third_party/`，请设置：

- `PICO_SDK_PATH`（指向 pico-sdk）
- `FREERTOS_KERNEL_PATH`（指向适配 RP2350 的 Raspberry Pi FreeRTOS-Kernel fork）

---

## 使用说明

### 1) USB Shell

连接 USB CDC 串口后进入 Letter Shell。

常用命令示例：

- `ps`：任务列表
- `cpu`：运行时统计（需开启相关 FreeRTOS 配置）
- `fs_info` / `ls` / `cat <path>`：littlefs 相关
- `users`：账户列表（含权限位与是否有密码）

### 2) Telnet Shell

1. 先确保设备联网（Wi‑Fi 已连上并有 IP）
2. root 登录后开启/配置 Telnet：

```sh
telnet_enable 1
telnet_port 2323
```

3. PC 端连接：

```bash
telnet <device_ip> 2323
```

查看状态：

```sh
telnet_status
```

## 如何烧录（写入开发板）

你可以用 **UF2 拖拽** 或 **picotool** 两种方式烧录。

### 方式 A：UF2 拖拽（最简单）

1. 让开发板进入 BOOTSEL 模式  
   - Pico 2 W：按住 **BOOTSEL** 再插 USB  
   - RP2350B Plus W：按该板子的 BOOT/BOOTSEL 操作流程
2. 电脑会出现一个可移动磁盘（RPI-RP2）
3. 将构建目录下生成的 `.uf2` 文件复制到该磁盘

> `.uf2` 文件名由 Pico SDK 生成，位于你选择的 `build-*` 目录中。

### 方式 B：picotool（便于脚本化）

在 BOOTSEL 模式下执行：

```powershell
picotool load -f path\to\your_firmware.uf2
picotool reboot
```

---

## 配置文件（持久化）

`wifi_sys.cfg`：设备侧持久化配置（位于 littlefs），包括但不限于：

- Wi‑Fi 自动连接相关
- 诊断开关与等级
- Telnet：`telnet_enable` / `telnet_port` / `telnet_idle_timeout_sec` / `telnet_takeover_window_sec`

---

## 目录结构（简述）

- `src/app/`：入口与任务编排（`main.c`）
- `src/adapters/cli/`：Letter Shell 命令表、USB/UART 传输、CLI 适配
- `src/services/fs/`：littlefs、Flash 分区、元数据
- `src/services/auth/`：账户与权限
- `src/services/remote_shell/`：Telnet 远程 Shell
- `src/services/out/`：输出路由封装（shell / log）
- `boards/`：板级配置与 Flash 布局 JSON
- `docs/`：需求/设计/归档文档

---

## 文档索引

- Flash 分区与 littlefs 保留：
  - `docs/flash-layout-littlefs-preserve-需求与归档.md`
  - `docs/design-flash-layout-littlefs-preserve-开发包与实现设计.md`
- Telnet Shell：
  - `docs/telnet-shell-需求与归档.md`
  - `docs/design-telnet-shell-开发包与实现设计.md`
- 命令新增规范：
  - `docs/CMD命令新增规范.md`

---

## License（许可证）

### 本仓库代码

除 `third_party/` 外，本仓库自有代码采用 **BSD-3-Clause**，详见 `LICENSE`（英文原文）与 `LICENSE_zh.md`（中文说明）。

### 第三方组件（节选）

`third_party/` 下各组件遵循各自上游 License（以各自目录内的 LICENSE 文件为准），常见包括：

- `third_party/pico-sdk`：见 `third_party/pico-sdk/LICENSE.TXT`
- `third_party/FreeRTOS-Kernel`：见 `third_party/FreeRTOS-Kernel/LICENSE.md`
- `third_party/littlefs`：BSD-3-Clause（见源码头部 SPDX 或上游声明）
- `third_party/letter-shell`：见 `third_party/letter-shell/LICENSE`
- `third_party/picotool-cache/picotool-src`：见 `third_party/picotool-cache/picotool-src/LICENSE.TXT`

