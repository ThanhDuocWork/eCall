cmake_minimum_required(VERSION 3.5...3.28)
project(Commander VERSION 1.0.0 LANGUAGES C CXX)

set(SOURCES
    src/main.cpp 
    src/CommanderHelper.cpp
    src/ServiceClient.cpp
    src/ServiceCommandHandler.cpp
)

include_directories(
    ./inc
)

include(src/CMakeLists.txt)

add_executable(commander ${SOURCES} ${SOURCE_SCRIPTS})

target_link_libraries(commander PRIVATE ServiceInterface Utils binder pthread)
