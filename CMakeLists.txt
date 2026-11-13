cmake_minimum_required(VERSION 3.20.0)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(xiao_ble_sense_predictive_analysis)

zephyr_include_directories(
    include
    src
    motor-check/edge-impulse-sdk/CMSIS/DSP/Include
    motor-check/edge-impulse-sdk/CMSIS/Core/Include
)

file(GLOB app_sources CONFIGURE_DEPENDS "src/*.c")
list(FILTER app_sources EXCLUDE REGEX
    ".*/src/(usb|thread2_usb_batch_transfer)\\.c$"
)

target_sources(app PRIVATE ${app_sources} src/ei_inference.cpp)

add_subdirectory(motor-check)

target_compile_definitions(app PRIVATE EI_CLASSIFIER_ALLOCATION_STATIC)