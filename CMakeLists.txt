cmake_minimum_required(VERSION 3.10)
project(uav_jetson_runtime LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra -Wpedantic)

# ----------------- Find Dependencies -----------------
# DPDK
find_package(PkgConfig REQUIRED)
pkg_check_modules(DPDK REQUIRED libdpdk)

# GStreamer
pkg_check_modules(GST REQUIRED gstreamer-1.0 gstreamer-app-1.0)

# Threads + JSON
find_package(Threads REQUIRED)
find_package(nlohmann_json REQUIRED)

# ----------------- Includes -----------------
include_directories(
    include
    ${DPDK_INCLUDE_DIRS}
    ${GST_INCLUDE_DIRS}
    /home/vtec/rplidar_sdk/sdk/include
    /home/vtec/rplidar_sdk/sdk/src
)

# ----------------- Sources ------------------
file(GLOB_RECURSE PROJECT_SOURCES "src/*.cpp")
file(GLOB_RECURSE RPLIDAR_SOURCES "/home/vtec/rplidar_sdk/sdk/src/*.cpp")

# Filter out non-Linux rplidar sources
list(FILTER RPLIDAR_SOURCES EXCLUDE REGEX "arch/macOS/")
list(FILTER RPLIDAR_SOURCES EXCLUDE REGEX "arch/win32/")

# ----------------- Build Executable ------------------
# YOU MUST DEFINE THE TARGET HERE FIRST
add_executable(uav_jetson_runtime
    ${PROJECT_SOURCES}
    ${RPLIDAR_SOURCES}
)

# ----------------- Linking ------------------
# NOW YOU CAN LINK LIBRARIES TO THE TARGET
target_link_libraries(uav_jetson_runtime PRIVATE        
    Threads::Threads
    nlohmann_json::nlohmann_json
    ${DPDK_LIBRARIES}   # Moved from top to bottom
    ${GST_LIBRARIES}
    pthread 
    dl
)