# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

idf_component_register(SRCS ${app_sources}
                       INCLUDE_DIRS "." "../components" "../include" "../build" "../components/peripheral_drivers"
                       REQUIRES ecudata statemachine peripheral_drivers CAN throttle ecu_measure telemetry CAN)
