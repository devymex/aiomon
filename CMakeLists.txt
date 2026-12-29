cmake_minimum_required(VERSION 3.25)

project(Aiomon VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if(MSVC)
    add_compile_options(/utf-8 /W4)
endif()

option(AIOMON_BUILD_GUI "Build the Qt Quick desktop panel" ON)
option(AIOMON_BUILD_TESTS "Build Qt Test unit tests" ON)
option(AIOMON_BUILD_GUI_TESTS "Build explicit GUI-resource smoke tests (requires GUI)" OFF)
if(AIOMON_BUILD_GUI_TESTS AND NOT AIOMON_BUILD_GUI)
    message(FATAL_ERROR "GUI tests require AIOMON_BUILD_GUI=ON")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network)

add_library(aiomon_core
    src/core/calendar.cpp
    src/core/calendar.h
    src/core/format.cpp
    src/core/format.h
    src/core/wind_icon.cpp
    src/core/wind_icon.h
)
target_link_libraries(aiomon_core PUBLIC Qt6::Core)
target_include_directories(aiomon_core PUBLIC src)

add_library(aiomon_platform
    src/platform/system_collector.h
    src/platform/platform_factory.h
)
target_link_libraries(aiomon_platform PUBLIC aiomon_core Qt6::Core Qt6::Network)
target_include_directories(aiomon_platform PUBLIC src)

if(WIN32)
    target_sources(aiomon_platform PRIVATE src/platform/windows/windows_system_collector.cpp)
    target_link_libraries(aiomon_platform PRIVATE iphlpapi pdh psapi ws2_32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(aiomon_platform PRIVATE src/platform/linux/linux_system_collector.cpp)
else()
    message(FATAL_ERROR "Aiomon currently targets Windows and Linux only")
endif()

add_library(aiomon_services
    src/services/app_paths.cpp
    src/services/app_paths.h
    src/services/config.cpp
    src/services/config.h
    src/services/credentials.cpp
    src/services/credentials.h
    src/services/data_service.cpp
    src/services/data_service.h
    src/services/diagnostic_log.cpp
    src/services/diagnostic_log.h
)
target_link_libraries(aiomon_services PUBLIC aiomon_core Qt6::Core Qt6::Network)
target_include_directories(aiomon_services PUBLIC src)
if(WIN32)
    target_link_libraries(aiomon_services PRIVATE crypt32)
endif()

add_executable(aiomon-cli src/cli/main.cpp)
target_link_libraries(aiomon-cli PRIVATE aiomon_core aiomon_platform aiomon_services Qt6::Core Qt6::Network)

if(AIOMON_BUILD_GUI)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick QuickControls2 Widgets)
    qt_standard_project_setup(REQUIRES 6.8)

    add_subdirectory(src/app)
    # Optional developer tool; the committed atlas needs no runtime generation.
    add_subdirectory(tools EXCLUDE_FROM_ALL)
endif()

include(CTest)
if(AIOMON_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    add_executable(aiomon-unit-tests
        tests/unit/test_calendar.cpp
    )
    target_link_libraries(aiomon-unit-tests PRIVATE aiomon_core Qt6::Test)
    add_test(NAME aiomon-unit-tests COMMAND aiomon-unit-tests)
    set_tests_properties(aiomon-unit-tests PROPERTIES LABELS "headless;unit")
    add_executable(aiomon-config-tests tests/unit/test_config.cpp)
    target_link_libraries(aiomon-config-tests PRIVATE aiomon_services Qt6::Test)
    add_test(NAME aiomon-config-tests COMMAND aiomon-config-tests)
    set_tests_properties(aiomon-config-tests PROPERTIES
        LABELS "headless;unit"
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_executable(aiomon-cli-tests tests/integration/test_cli.cpp)
    add_executable(aiomon-services-tests tests/unit/test_services.cpp)
    target_link_libraries(aiomon-services-tests PRIVATE aiomon_services Qt6::Test)
    add_test(NAME aiomon-services-tests COMMAND aiomon-services-tests)
    set_tests_properties(aiomon-services-tests PROPERTIES LABELS "headless;unit" TIMEOUT 30)
    target_link_libraries(aiomon-cli-tests PRIVATE Qt6::Core Qt6::Test)
    target_compile_definitions(aiomon-cli-tests PRIVATE AIOMON_CLI_PATH="$<TARGET_FILE:aiomon-cli>")
    add_dependencies(aiomon-cli-tests aiomon-cli)
    add_test(NAME aiomon-cli-tests COMMAND aiomon-cli-tests)
    set_tests_properties(aiomon-cli-tests PROPERTIES
        LABELS "headless;integration"
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        TIMEOUT 30)
    if(WIN32)
        add_executable(aiomon-windows-disk-tests tests/integration/test_windows_disk.cpp)
        target_link_libraries(aiomon-windows-disk-tests PRIVATE aiomon_platform Qt6::Test)
        add_test(NAME aiomon-windows-disk-tests COMMAND aiomon-windows-disk-tests)
        set_tests_properties(aiomon-windows-disk-tests PROPERTIES LABELS "headless;integration" TIMEOUT 30)
    endif()
    if(AIOMON_BUILD_GUI_TESTS)
        add_executable(aiomon-panel-tests tests/qml/test_panel.cpp
            src/app/dashboard_controller.cpp src/app/dashboard_controller.h src/app/dashboard_data.cpp
            src/app/system_sampler.cpp src/app/system_sampler.h)
        qt_add_resources(aiomon-panel-tests aiomon_test_qml PREFIX "/" FILES
            qml/Main.qml qml/WindIcon.qml assets/weather/wind-atlas.png
            assets/fonts/qweather-icons.ttf assets/fonts/QWeather-LICENSE.txt)
        target_link_libraries(aiomon-panel-tests PRIVATE aiomon_core aiomon_platform aiomon_services
            Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets Qt6::Test)
        add_test(NAME aiomon-panel-tests COMMAND aiomon-panel-tests)
        set_tests_properties(aiomon-panel-tests PROPERTIES LABELS "gui;smoke" TIMEOUT 30)
    endif()
endif()

