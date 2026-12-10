cmake_minimum_required(VERSION 3.5...3.28)
project(ServiceCommon)

add_library(
    ServiceInterface STATIC
    ServiceInterface/src/ServiceInterface.cpp
    ServiceInterface/src/ServiceReceiver.cpp
)

set_target_properties(ServiceInterface PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(
    ServiceInterface PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/ServiceInterface/inc
)

target_link_libraries(ServiceInterface PUBLIC binder)

add_library(
    ServiceBase STATIC
    ServiceBase/src/ServiceBase.cpp
)

set_target_properties(ServiceBase PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(
    ServiceBase PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/ServiceBase/inc
)

target_link_libraries(ServiceBase PUBLIC ServiceInterface Utils binder pthread)
