cmake_minimum_required(VERSION 3.5...3.28)
project(ECallApp)
add_definitions(-Wl,--copy-dt-needed-entries)
set(
    SOURCES
    src/main.cpp
    src/ECallApp.cpp
    src/Adapters/AudioAdapter.cpp
    src/Adapters/HMIAdapter.cpp
    src/Adapters/MqttAdapter.cpp
    src/Adapters/OtaAdapter.cpp
    src/StateMachine/StateMachine.cpp
    src/StateMachine/ECallStates.cpp
    src/StateMachine/McuStatus.cpp
    src/StateMachine/OtaStates.cpp
    src/StateMachine/OtaTrialState.cpp
)

include_directories(
    ./inc
    ./inc/Adapters
    ./inc/StateMachine
)

add_executable(ECallApp ${SOURCES})

target_link_libraries(ECallApp PRIVATE ServiceInterface Utils binder pthread)
