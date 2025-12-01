# === Pico VS Code support ===
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()

set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)

set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if(EXISTS ${picoVscode})
    include(${picoVscode})
endif()

cmake_minimum_required(VERSION 3.13)
project(SmartEnv C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(PICO_BOARD pico_w)

include(pico_sdk_import.cmake)
pico_sdk_init()

# ===== Subdirectories =====
add_subdirectory(lib/Config)
add_subdirectory(lib/OLED)
add_subdirectory(lib/Fonts)
add_subdirectory(lib/GUI)
add_subdirectory(lib/SHTC3)
add_subdirectory(lib/SGP40)
add_subdirectory(lib/QMI8658)

# ===== Include dirs =====
include_directories(
    .
    lib/Config
    lib/OLED
    lib/Fonts
    lib/GUI
    lib/SHTC3
    lib/SGP40
    lib/QMI8658
)

# ===== Executable =====
add_executable(SmartEnv SmartEnv.c)

# 🔥 FIX: Змушуємо CMake лінкувати C, а не C++
set_target_properties(SmartEnv PROPERTIES LINKER_LANGUAGE C)

# 🔥 FIX: правильне ім’я ELF-файлу
set_target_properties(SmartEnv PROPERTIES OUTPUT_NAME "SmartEnv.elf")

pico_enable_stdio_usb(SmartEnv 1)
pico_enable_stdio_uart(SmartEnv 0)

target_link_libraries(SmartEnv
    pico_stdlib
    pico_lwip
    pico_cyw43_arch_lwip_threadsafe_background
    hardware_i2c
    hardware_spi
    hardware_pwm
    hardware_adc
    Config
    OLED
    GUI
    Fonts
    SGP40
    SHTC3
    QMI8658
)

pico_set_program_name(SmartEnv "SmartEnv")
pico_set_program_version(SmartEnv "0.1")

pico_add_extra_outputs(SmartEnv)
