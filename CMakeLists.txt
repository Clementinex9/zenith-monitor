cmake_minimum_required(VERSION 3.22)
project(zenith-monitor VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network DBus Test)

add_library(zenith_core STATIC
    src/formatters.cpp
    src/battery.cpp
    src/power_control.cpp
    src/metrics.cpp
    src/runtime.cpp
    src/theme.cpp
    src/icons.cpp
    src/widgets.cpp
    src/dashboard.cpp
    src/hud.cpp
    src/app_controller.cpp
    assets/resources.qrc
)

target_include_directories(zenith_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(zenith_core PRIVATE
    -Wall -Wextra -Wpedantic
)

target_link_libraries(zenith_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
    ${CMAKE_DL_LIBS}
)

add_executable(zenith-monitor
    src/main.cpp
)

target_compile_options(zenith-monitor PRIVATE
    -Wall -Wextra -Wpedantic
)

target_link_libraries(zenith-monitor PRIVATE zenith_core)

enable_testing()

add_executable(test_zenith
    tests/test_zenith.cpp
)

target_compile_options(test_zenith PRIVATE
    -Wall -Wextra -Wpedantic
)

target_link_libraries(test_zenith PRIVATE
    zenith_core
    Qt6::Test
)

add_test(NAME zenith_unit_tests COMMAND test_zenith)
