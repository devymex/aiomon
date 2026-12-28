# Keep Qt's recursive import scan rooted at app sources, not the project root
# (which may contain an ignored local Qt SDK and standalone test copies).
qt_add_executable(aiomon WIN32 main.cpp dashboard_controller.cpp dashboard_data.cpp
    dashboard_controller.h system_sampler.cpp system_sampler.h)
# Ubuntu ships QML plugins as runtime modules, without imported CMake link
# targets. Shared Qt loads them dynamically; no static QML import step is needed.
# Keep scanning enabled for Windows deployment and any static Qt build.
get_target_property(aiomon_qt_core_type Qt6::Core TYPE)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND aiomon_qt_core_type STREQUAL "SHARED_LIBRARY")
    set_target_properties(aiomon PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
endif()
qt_add_resources(aiomon aiomon_qml
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES "${PROJECT_SOURCE_DIR}/qml/Main.qml"
        "${PROJECT_SOURCE_DIR}/qml/WindIcon.qml"
        "${PROJECT_SOURCE_DIR}/assets/weather/wind-atlas.png"
        "${PROJECT_SOURCE_DIR}/assets/fonts/qweather-icons.ttf"
        "${PROJECT_SOURCE_DIR}/assets/fonts/QWeather-LICENSE.txt"
)
target_link_libraries(aiomon PRIVATE aiomon_core aiomon_platform aiomon_services
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets)
set_target_properties(aiomon PROPERTIES
    WIN32_EXECUTABLE TRUE
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
