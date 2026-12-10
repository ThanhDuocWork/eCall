cmake_minimum_required(VERSION 3.5...3.28)
project(HMIMgrSrv)

set(
    SOURCES
    src/main.cpp
    src/HMIMgrSrv.cpp
)

add_executable(HMIMgrSrv ${SOURCES})

target_include_directories(HMIMgrSrv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/inc)

target_link_libraries(HMIMgrSrv PRIVATE ServiceBase ServiceInterface Utils binder pthread)
