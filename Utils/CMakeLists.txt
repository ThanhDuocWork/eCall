cmake_minimum_required(VERSION 3.5...3.28)
project(Utils)

if(NOT TARGET binder)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../Services/servicemanager/libs ${CMAKE_CURRENT_BINARY_DIR}/servicemanager_libs)
    add_library(binder ALIAS servicebinder)
endif()

if(NOT TARGET json-c)
    find_library(JSON_C_LIBRARY NAMES json-c REQUIRED)
    add_library(json-c SHARED IMPORTED)
    set_target_properties(json-c PROPERTIES IMPORTED_LOCATION "${JSON_C_LIBRARY}")
endif()

set(
    SOURCES
    Button/src/Button.cpp
    GpioRaspberryPi/src/gpioRaspberryPi.cpp
    JsonParser/src/JsonPayload.cpp
    LedHandle/src/LedHandle.cpp
    Logger/src/Logger.cpp
    MessageHandler/src/MessageHandler.cpp 
    TimerHandler/src/TimerHandler.cpp
    Utils/src/Utils.cpp
    ApplicationBase/src/ApplicationBase.cpp
    ApplicationBase/src/SignalWaiter.cpp
)

add_library(Utils SHARED ${SOURCES})
add_definitions(-std=c++17)

target_include_directories(
    Utils PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}/Button/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/GpioRaspberryPi/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/JsonParser/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/LedHandle/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Logger/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/MessageHandler/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/TimerHandler/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Utils/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/../Services/servicemanager
    ${CMAKE_CURRENT_SOURCE_DIR}/../Services/servicemanager/libs/utils
    ${CMAKE_CURRENT_SOURCE_DIR}/../Services/servicemanager/libs/include
    ${CMAKE_CURRENT_SOURCE_DIR}/ApplicationBase/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/ReceiverRegistry/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/ServiceDeathRecipient/inc
)

target_link_libraries(Utils PUBLIC json-c binder pthread)

install(TARGETS Utils DESTINATION ${CMAKE_SOURCE_DIR})