cmake_minimum_required(VERSION 3.25)

# Can bootstrap the committed PNG without configuring the application resources.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(AiomonArtwork LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Gui)
endif()

add_executable(aiomon-generate-wind-atlas generate_wind_atlas.cpp)
set_target_properties(aiomon-generate-wind-atlas PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(aiomon-generate-wind-atlas PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../src")
target_link_libraries(aiomon-generate-wind-atlas PRIVATE Qt6::Gui)
if(MSVC)
    target_compile_options(aiomon-generate-wind-atlas PRIVATE /utf-8)
endif()
