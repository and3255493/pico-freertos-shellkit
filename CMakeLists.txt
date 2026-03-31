cmake_minimum_required(VERSION 3.13)



set(APP_BOARD "pico2w" CACHE STRING "Target board: pico2w | ws_rp2350b_plus_w")
set_property(CACHE APP_BOARD PROPERTY STRINGS pico2w ws_rp2350b_plus_w)

if(APP_BOARD STREQUAL "ws_rp2350b_plus_w")
    # Use local custom board header (not bundled in Pico SDK by default)
    set(PICO_BOARD_HEADER_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/boards")
    set(PICO_BOARD waveshare_rp2350b_plus_w CACHE STRING "Board type" FORCE)
else()
    set(PICO_BOARD pico2_w CACHE STRING "Board type" FORCE)
endif()



# cmake-gui 常把 PICO_SDK_PATH 存成空字符串；set(... CACHE) 无 FORCE 时无法覆盖已有缓存，导致 import 失败
set(_PICO_SDK_BUNDLE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/pico-sdk")
if(EXISTS "${_PICO_SDK_BUNDLE}/pico_sdk_init.cmake")
    if(NOT PICO_SDK_PATH OR NOT EXISTS "${PICO_SDK_PATH}/pico_sdk_init.cmake")
        set(PICO_SDK_PATH "${_PICO_SDK_BUNDLE}" CACHE PATH "Path to the Raspberry Pi Pico SDK" FORCE)
    endif()
endif()



include(pico_sdk_import.cmake)



project(pico2w_freertos C CXX ASM)



set(CMAKE_C_STANDARD 11)

set(CMAKE_CXX_STANDARD 17)



if (PICO_SDK_VERSION_STRING VERSION_LESS "2.2.0")

    message(FATAL_ERROR "Pico SDK 2.2.0 or later required (found ${PICO_SDK_VERSION_STRING})")

endif()



# Picotool：使用相对工程根的固定目录，整目录迁移后重新 cmake 仍指向同一路径逻辑；见 third_party/pico-sdk/tools/Findpicotool.cmake
set(PICOTOOL_FETCH_FROM_GIT_PATH "${CMAKE_SOURCE_DIR}/third_party/picotool-cache" CACHE PATH "Picotool fetch/install root (SDK Findpicotool)" FORCE)

# Prefer cmake/Findpicotool.cmake: skip FetchContent when scripts/fetch_picotool.cmd already filled picotool-src
list(INSERT CMAKE_MODULE_PATH 0 "${CMAKE_SOURCE_DIR}/cmake")

pico_sdk_init()

# -----------------------------------------------------------------------------
# Flash layout (APP / littlefs / META) - generated header
# -----------------------------------------------------------------------------
set(FLASH_LAYOUT_JSON "")
if(APP_BOARD STREQUAL "ws_rp2350b_plus_w")
    set(FLASH_LAYOUT_JSON "${CMAKE_SOURCE_DIR}/boards/flash_layout_ws_rp2350b_plus_w.json")
    set(FLASH_SIZE_BYTES 16777216)
    set(FS_META_SIZE_BYTES 65536)
    set(FS_SIZE_BYTES 10485760)
else()
    # default pico2w
    set(FLASH_LAYOUT_JSON "${CMAKE_SOURCE_DIR}/boards/flash_layout_pico2w.json")
    set(FLASH_SIZE_BYTES 4194304)
    set(FS_META_SIZE_BYTES 65536)
    set(FS_SIZE_BYTES 2097152)
endif()
math(EXPR FS_OFFSET_BYTES "${FLASH_SIZE_BYTES} - ${FS_META_SIZE_BYTES} - ${FS_SIZE_BYTES}")

set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED_DIR}")
set(FLASH_LAYOUT_H "${GENERATED_DIR}/flash_layout.h")

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(
    OUTPUT "${FLASH_LAYOUT_H}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/gen_flash_layout.py" "${FLASH_LAYOUT_JSON}" "${FLASH_LAYOUT_H}"
    DEPENDS "${FLASH_LAYOUT_JSON}" "${CMAKE_SOURCE_DIR}/scripts/gen_flash_layout.py"
    COMMENT "Generating flash_layout.h from ${FLASH_LAYOUT_JSON}"
    VERBATIM
)
add_custom_target(flash_layout_gen DEPENDS "${FLASH_LAYOUT_H}")



include(freertos/FreeRTOS_Kernel_import.cmake)



set(CLI_BACKEND "NONE" CACHE STRING "Serial CLI: NONE | LETTER_SHELL")

set_property(CACHE CLI_BACKEND PROPERTY STRINGS NONE LETTER_SHELL)



set(CLI_TRANSPORT "USB" CACHE STRING "CLI 传输层（LETTER_SHELL）: USB=CDC 与 printf 同线 | UART=uart0(GPIO0/1)")

set_property(CACHE CLI_TRANSPORT PROPERTY STRINGS USB UART)



option(CLI_DEBUG_TASK_CTL "Letter Shell: 启用 suspend/resume（调试，危险）" OFF)

# Waveshare RP2350B-Plus-W: optional dual-core FreeRTOS SMP
set(WS_DUALCORE OFF CACHE BOOL "ws_rp2350b_plus_w only: enable FreeRTOS SMP dual-core (configNUMBER_OF_CORES=2)")
if(NOT APP_BOARD STREQUAL "ws_rp2350b_plus_w")
    set(WS_DUALCORE OFF CACHE BOOL "" FORCE)
endif()



set(APP_SRCS
    src/app/main.c
    src/bsp/freertos_run_time_port.c
    src/bsp/freertos_static_alloc.c
    src/bsp/cpu_cores_stats.c
    src/services/fs/app_lfs.c
    src/services/fs/fs_meta.c
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/littlefs/lfs.c
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/littlefs/lfs_util.c
)



if(CLI_BACKEND STREQUAL "LETTER_SHELL")

    set(PICO_CLI_BACKEND_VAL 1)

else()

    set(PICO_CLI_BACKEND_VAL 0)

endif()



if(CLI_BACKEND STREQUAL "NONE")

    set(PICO_CLI_TRANSPORT_USB_VAL 0)

elseif(CLI_TRANSPORT STREQUAL "USB")

    set(PICO_CLI_TRANSPORT_USB_VAL 1)

else()

    set(PICO_CLI_TRANSPORT_USB_VAL 0)

endif()



message(STATUS "CLI_BACKEND=${CLI_BACKEND} CLI_TRANSPORT=${CLI_TRANSPORT} -> PICO_CLI_BACKEND=${PICO_CLI_BACKEND_VAL} PICO_CLI_TRANSPORT_USB=${PICO_CLI_TRANSPORT_USB_VAL}")



if(NOT CLI_BACKEND STREQUAL "NONE")

    list(APPEND APP_SRCS

        src/adapters/cli/cli_uart.c

        src/adapters/cli/cli.c

        src/adapters/cli/cli_rtos_cmds.c

        src/adapters/cli/cli_fs_cmds.c

    )

    if(CLI_BACKEND STREQUAL "LETTER_SHELL")

        list(APPEND APP_SRCS

            src/adapters/cli/cli_letter_shell.c

            src/services/auth/shell_auth.c

            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/letter-shell/src/shell.c

            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/letter-shell/src/shell_ext.c

            src/adapters/cli/shell_cmd_list.c

        )

        if(PICO_CYW43_SUPPORTED)

            list(APPEND APP_SRCS

                src/adapters/cli/cli_wifi_cmds.c

            )

        endif()

    endif()

endif()



if(PICO_CYW43_SUPPORTED OR CLI_BACKEND STREQUAL "LETTER_SHELL")

    list(APPEND APP_SRCS

        src/services/diag/diag.c

        src/services/diag/diag_ring.c

        src/services/diag/diag_sink.c

        src/services/diag/diag_policy.c

        src/services/net/wifi_system_config.c

        src/adapters/cli/console_port.c

    )

endif()



if(CLI_BACKEND STREQUAL "LETTER_SHELL")

    list(APPEND APP_SRCS

        src/adapters/cli/cli_diag_cmds.c
        src/adapters/cli/cli_telnet_cmds.c
        src/services/remote_shell/remote_shell_telnet.c
        src/services/remote_shell/remote_shell_shell_adapter.c
        src/services/out/out_shell.c
        src/services/out/out_log.c

    )

endif()



add_executable(pico2w_freertos ${APP_SRCS})
add_dependencies(pico2w_freertos flash_layout_gen)

if(PICO_CYW43_SUPPORTED)
    target_sources(
        pico2w_freertos
        PRIVATE
            src/services/net/wifi_cred_store.c
            src/services/net/wifi_worker.c
            src/services/net/wifi_auto.c
    )
endif()

target_compile_definitions(pico2w_freertos PRIVATE

    PICO_CLI_BACKEND=${PICO_CLI_BACKEND_VAL}

    PICO_CLI_TRANSPORT_USB=${PICO_CLI_TRANSPORT_USB_VAL}

    $<$<BOOL:${WS_DUALCORE}>:configNUMBER_OF_CORES=2>
    $<$<NOT:$<BOOL:${WS_DUALCORE}>>:configNUMBER_OF_CORES=1>

    LFS_THREADSAFE=1

)



if(PICO_CYW43_SUPPORTED OR CLI_BACKEND STREQUAL "LETTER_SHELL")

    target_compile_definitions(pico2w_freertos PRIVATE PICO_DIAG_ENABLE=1)

endif()



if(CLI_DEBUG_TASK_CTL)

    target_compile_definitions(pico2w_freertos PRIVATE CLI_DEBUG_TASK_CTL=1)

endif()



if(CLI_BACKEND STREQUAL "LETTER_SHELL")

    target_compile_definitions(pico2w_freertos PRIVATE

        "SHELL_CFG_USER=\"shell_cfg_user.h\""

    )

endif()



target_include_directories(pico2w_freertos PRIVATE

    ${CMAKE_CURRENT_SOURCE_DIR}/freertos

    ${CMAKE_CURRENT_SOURCE_DIR}/src/app

    ${CMAKE_CURRENT_SOURCE_DIR}/src/bsp

    ${CMAKE_CURRENT_SOURCE_DIR}/src/config

    ${CMAKE_CURRENT_SOURCE_DIR}/src/services/fs

    ${CMAKE_CURRENT_SOURCE_DIR}/src/services/auth

    ${CMAKE_CURRENT_SOURCE_DIR}/src/adapters/cli

    ${CMAKE_CURRENT_SOURCE_DIR}/src/services/remote_shell

    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/littlefs

    ${GENERATED_DIR}

)

if(PICO_CYW43_SUPPORTED OR CLI_BACKEND STREQUAL "LETTER_SHELL")

    target_include_directories(
        pico2w_freertos
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/services/net
            ${CMAKE_CURRENT_SOURCE_DIR}/src/services/diag
    )

endif()



if(CLI_BACKEND STREQUAL "LETTER_SHELL")

    target_include_directories(pico2w_freertos PRIVATE

        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/letter-shell/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/services/out

    )

endif()





target_link_libraries(pico2w_freertos PRIVATE

    pico_async_context_freertos

    FreeRTOS-Kernel-Heap4

    pico_stdlib

    hardware_uart

    hardware_watchdog

    hardware_flash

    pico_flash

)

# -----------------------------------------------------------------------------
# F5: build guard - refuse artifacts that would overlap FS region
# -----------------------------------------------------------------------------
add_custom_command(
    TARGET pico2w_freertos
    POST_BUILD
    COMMAND ${CMAKE_COMMAND}
            -DELF=$<TARGET_FILE:pico2w_freertos>
            -DFS_OFFSET=${FS_OFFSET_BYTES}
            -P ${CMAKE_SOURCE_DIR}/cmake/check_flash_bounds.cmake
    COMMENT "Checking flash bounds against FS offset"
    VERBATIM
)

# FreeRTOS SMP 双核时，必须初始化两核的 flash_safe_execute_core_init()；不能假定 core1 安全
if (WS_DUALCORE)
    target_compile_definitions(pico2w_freertos PRIVATE PICO_FLASH_ASSUME_CORE1_SAFE=0)
else()
    target_compile_definitions(pico2w_freertos PRIVATE PICO_FLASH_ASSUME_CORE1_SAFE=1)
endif()



if (PICO_CYW43_SUPPORTED)

    target_link_libraries(pico2w_freertos PRIVATE

        pico_cyw43_arch_lwip_sys_freertos

    )

endif()

if(CLI_BACKEND STREQUAL "LETTER_SHELL")

    target_link_libraries(pico2w_freertos PRIVATE pico_sha256)

endif()



pico_enable_stdio_usb(pico2w_freertos 1)

if(CLI_BACKEND STREQUAL "NONE")

    pico_enable_stdio_uart(pico2w_freertos 1)

else()

    pico_enable_stdio_uart(pico2w_freertos 0)

endif()



pico_add_extra_outputs(pico2w_freertos)

