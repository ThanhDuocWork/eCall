cmake_minimum_required(VERSION 3.5...3.28)
project(MqttMgrSrv)

set(
    SOURCES
    src/main.cpp
    src/MqttMgrSrv.cpp
)

add_executable(MqttMgrSrv ${SOURCES})

target_include_directories(MqttMgrSrv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/inc)

target_link_libraries(MqttMgrSrv PRIVATE ServiceBase ServiceInterface Utils binder pthread)
