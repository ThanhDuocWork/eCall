cmake_minimum_required(VERSION 3.5...3.28)
project(OtaMgrSrv)

set(
    SOURCES
    src/main.cpp
    src/OtaMgrSrv.cpp
    src/OtaCodec.cpp
    src/UartPort.cpp
)

add_executable(OtaMgrSrv ${SOURCES})

target_include_directories(OtaMgrSrv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/inc)

target_link_libraries(OtaMgrSrv PRIVATE ServiceBase ServiceInterface Utils binder pthread)
