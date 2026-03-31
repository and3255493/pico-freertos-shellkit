# Pico 2 W + 官方 pico-sdk + 官方 FreeRTOS-Kernel
# 依赖: CMake、ARM GCC (Pico)、Ninja 或 Make、git
#
# 首次准备（任选其一）:
#   1) 设置环境变量 PICO_SDK_PATH 指向已克隆的 pico-sdk
#   2) 在配置时打开从 git 拉取 SDK: make configure PICO_SDK_FETCH_FROM_GIT=1
#
# FreeRTOS 内核（必选其一）:
#   Pico 2 / RP2350 需使用 Raspberry Pi 维护的 fork（含 RP2350_ARM_NTZ 端口），不要用上游 FreeRTOS/FreeRTOS-Kernel 单仓库。
#   - 克隆到 third_party/FreeRTOS-Kernel:
#       git clone --depth 1 https://github.com/raspberrypi/FreeRTOS-Kernel.git third_party/FreeRTOS-Kernel
#   - 或设置环境变量 FREERTOS_KERNEL_PATH
#
# Windows 主机工具链: 构建 pioasm、picotool 需要本机 C/C++（与 arm-none-eabi 无关）。
#   未装 Visual Studio 时，可安装 WinLibs MinGW，并在当前 shell 设置例如:
#     set CC=...\mingw64\bin\gcc.exe
#     set CXX=...\mingw64\bin\g++.exe
#     set RC=...\mingw64\bin\windres.exe
#
# ARM 交叉编译器（若 CMake 找不到）:
#     set PICO_TOOLCHAIN_PATH=C:\Program Files (x86)\GNU Arm Embedded Toolchain\10 2020-q4-major
#
BUILD_DIR ?= build
CMAKE_GENERATOR ?= Ninja
CMAKE ?= cmake
# 串口 CLI：留空=不覆盖 CMake 缓存（沿用上次 cmake -D 或 build/CMakeCache.txt）；
# 显式指定：NONE | LETTER_SHELL | FREERTOS_PLUS_CLI
# 注意：若写死 CLI_BACKEND ?= NONE，则每次 make 都会 -DCLI_BACKEND=NONE，覆盖你在命令行 cmake 里选的值。
CLI_BACKEND ?=
# CLI 传输：USB | UART（与 CMake 变量 CLI_TRANSPORT 一致）。留空=不覆盖缓存
CLI_TRANSPORT ?=

CMAKE_ARGS += -S . -B $(BUILD_DIR)
CMAKE_ARGS += -G "$(CMAKE_GENERATOR)"
CMAKE_ARGS += -DPICO_BOARD=pico2_w
ifneq ($(strip $(CLI_BACKEND)),)
  CMAKE_ARGS += -DCLI_BACKEND=$(CLI_BACKEND)
endif
ifneq ($(strip $(CLI_TRANSPORT)),)
  CMAKE_ARGS += -DCLI_TRANSPORT=$(CLI_TRANSPORT)
endif
ifneq ($(strip $(PICO_SDK_PATH)),)
  CMAKE_ARGS += -DPICO_SDK_PATH=$(PICO_SDK_PATH)
endif
ifeq ($(PICO_SDK_FETCH_FROM_GIT),1)
  CMAKE_ARGS += -DPICO_SDK_FETCH_FROM_GIT=1
endif
ifneq ($(strip $(PICO_TOOLCHAIN_PATH)),)
  CMAKE_ARGS += -DPICO_TOOLCHAIN_PATH=$(PICO_TOOLCHAIN_PATH)
endif
ifneq ($(strip $(FREERTOS_KERNEL_PATH)),)
  CMAKE_ARGS += -DFREERTOS_KERNEL_PATH=$(FREERTOS_KERNEL_PATH)
else
  CMAKE_ARGS += -DFREERTOS_KERNEL_PATH=$(CURDIR)/third_party/FreeRTOS-Kernel
endif

.PHONY: all configure build clean

all: build

configure:
	$(CMAKE) $(CMAKE_ARGS)

build: configure
	$(CMAKE) --build $(BUILD_DIR)

clean:
	$(CMAKE) --build $(BUILD_DIR) --target clean

distclean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)
