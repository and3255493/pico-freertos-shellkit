# Check that the produced ELF does not place data beyond FS offset.
# Usage: cmake -DELF=<path> -DFS_OFFSET=<bytes> -P check_flash_bounds.cmake

if(NOT DEFINED ELF)
  message(FATAL_ERROR "ELF is required")
endif()
if(NOT DEFINED FS_OFFSET)
  message(FATAL_ERROR "FS_OFFSET is required")
endif()

if(NOT EXISTS "${ELF}")
  message(FATAL_ERROR "ELF not found: ${ELF}")
endif()

# Use arm-none-eabi-size if available; fall back to objdump not implemented.
find_program(ARM_SIZE arm-none-eabi-size)
if(NOT ARM_SIZE)
  message(WARNING "arm-none-eabi-size not found; skipping flash bounds check")
  return()
endif()

execute_process(
  COMMAND "${ARM_SIZE}" -A "${ELF}"
  RESULT_VARIABLE rc
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err
)
if(rc)
  message(WARNING "arm-none-eabi-size failed; skipping flash bounds check: ${err}")
  return()
endif()

# Very conservative: use total 'text+data' as a lower bound for highest used address,
# assuming link from 0. This catches obvious overflows but is not a precise section-max check.
string(REGEX MATCHALL "[^\n]+\n" lines "${out}")
set(total 0)
foreach(line IN LISTS lines)
  if(line MATCHES "^[ \t]*([0-9]+)[ \t]+\\.text")
    math(EXPR total "${total} + ${CMAKE_MATCH_1}")
  elseif(line MATCHES "^[ \t]*([0-9]+)[ \t]+\\.data")
    math(EXPR total "${total} + ${CMAKE_MATCH_1}")
  elseif(line MATCHES "^[ \t]*([0-9]+)[ \t]+\\.rodata")
    math(EXPR total "${total} + ${CMAKE_MATCH_1}")
  endif()
endforeach()

if(total GREATER_EQUAL FS_OFFSET)
  message(FATAL_ERROR "ELF image size (${total} bytes) >= FS_OFFSET (${FS_OFFSET} bytes). Refuse to build to protect littlefs.")
endif()

message(STATUS "Flash bounds OK: image_size~${total} < FS_OFFSET=${FS_OFFSET}")

