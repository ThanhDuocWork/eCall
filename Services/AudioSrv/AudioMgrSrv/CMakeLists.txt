cmake_minimum_required(VERSION 3.5...3.28)
project(AudioMgrSrv)

set(
    SOURCES
    src/main.cpp
    src/AudioMgrSrv.cpp
    src/PlayAudio.cpp
)

add_executable(AudioMgrSrv ${SOURCES})

target_include_directories(AudioMgrSrv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/inc)

target_link_libraries(AudioMgrSrv PRIVATE ServiceBase ServiceInterface Utils binder asound pthread)
