#!/bin/sh
set -e
# Define color
GREEN='\033[0;32m'
RED='\033[0;31m'
BLUE='\033[0;34m'
PURPLE='\033[0;35m'
CYAN='\033[0;36m'
NC='\033[0m' # No Color

# Status of environment
ENV_STATE="1"
#Default variables
OUTPUT_DIR="output/"
PACKAGE_DIR="output/package/"
N_CPU=`nproc`
BUILD_MODE="debug"
BUILD_ARGS=""
APP_NAME=""
FORCE_BUILD="0"
CUSTOM_ARG_LIST=""
TARGET="native"
DOCKER_IMAGE="ecall-pi4"
CMAKE_TOOLCHAIN_ARG=""
CROSS_CC="aarch64-linux-gnu-gcc"
#===================Define local function===========================================
println()
{
    echo $1$2${NC}
}

check_tool()
{
    println $NC "Checking $1"
    STATE=`$1 --help 2>/dev/null || true`
    if ! [ "$STATE" = '' ]; then
    println $GREEN "-> Installed"
    else
        println  $RED "-> Not Installed"
        ENV_STATE="0"
    fi
}

check_library()
{
    println $NC "Checking library $1"
    STATE=`ldconfig -p | grep "$1" || true`
    echo $STATE
    if ! [ "$STATE" = '' ]; then
        println $GREEN "-> Installed"
    else
        println  $RED "-> Not Installed"
        ENV_STATE='false'
    fi
}

print_help()
{
    println $NC "./build.sh <OPTIONS>"
    println $NC "OPTIONS:"
    println $NC "\t-release: Build application in release mode. Default is debug mode"
    println $NC "\t-debug: Build application in debug mode"
    println $NC "\t-app <app_name>: Build specific application"
    println $NC "\t-f: Force build without checking environment"
    println $NC "\t-arg <argument list>: Custom argument list"
    println $NC "\t-pi4: Cross-build for Raspberry Pi 4 (aarch64) inside Docker image $DOCKER_IMAGE, output in output-arm64/"
}

check_environment()
{
    # Checking installed tool
    println $NC "Checking environment..."
    check_tool "cmake"
    check_tool "make"
    check_tool "gcc"
    check_tool "g++"

    # Checking installed libraries
    check_library "libasound"

    #Checking kernel header
    println $NC "Check kernel header version $(uname -r)"
    if [ -d /lib/modules/$(uname -r)/ ]; then
        println $GREEN "-> Installed"
    else
        println  $RED "-> Not Installed"
        ENV_STATE="0"
    fi

    # Final result, do action?
    if ! [ $ENV_STATE = "1" ];then
        return 1;
    fi
    return 0;
}
#==================================================================================

#====================================MAIN==========================================
for ARG in "$@"
do
    if [ "$ARG" = "-pi4" ];then
        TARGET="pi4"
    fi
done

if [ $TARGET = "pi4" ] && [ "$IN_CONTAINER" != "1" ];then
    println $GREEN "Building Docker image $DOCKER_IMAGE"
    docker build -t $DOCKER_IMAGE docker/
    println $GREEN "Running cross-build inside $DOCKER_IMAGE"
    docker run --rm \
        --user "$(id -u):$(id -g)" \
        -v "$(pwd)":/src \
        -w /src \
        -e IN_CONTAINER=1 \
        -e HOME=/tmp \
        $DOCKER_IMAGE ./build.sh "$@"
    exit $?
fi

while [ 1 -le $# ]
do
    if [ $1 = "-release" ];then
        BUILD_MODE="release"
        shift 1;
    elif [ $1 = "-debug" ];then
        BUILD_MODE="debug"
        shift 1;
    elif [ $1 = "-app" ];then
        shift 1;
        APP_NAME=$1
        shift 1;
    elif [ $1 = "-arg" ];then
        shift 1;
        CUSTOM_ARG_LIST=$1
        shift 1;
    elif [ $1 = "-f" ];then
        FORCE_BUILD="1"
        shift 1;
    elif [ $1 = "-pi4" ];then
        shift 1;
    elif [ $1 = "-h" ];then
        print_help
        exit 0
    else
        println  $RED "Unknown option: '$1'"
        print_help
        exit 1
    fi
done

if [ $TARGET = "pi4" ];then
    OUTPUT_DIR="output-arm64/"
    PACKAGE_DIR="output-arm64/package/"
    FORCE_BUILD="1"
    CMAKE_TOOLCHAIN_ARG="-DCMAKE_TOOLCHAIN_FILE=$(pwd)/docker/toolchain-arm64.cmake"
fi

# Checking force build
if ! [ $FORCE_BUILD = "1" ];then
    if ! check_environment; then
        println $RED "Environment is not enough for building software, please check"
        exit 1
    fi
fi

# Checking build mode
if [ $BUILD_MODE = "debug" ];then
    BUILD_ARGS="-std=c++0x -Werror -g -D_STD_LOG_"
elif [ $BUILD_MODE = "release" ];then
    BUILD_ARGS="-std=c++17 -Werror"
fi

rm -rf $OUTPUT_DIR
if [ ! -d $OUTPUT_DIR ];then
    println $GREEN "Creating output directory at $OUTPUT_DIR"
    mkdir -p $OUTPUT_DIR
fi

#=================================RUN CODE GEN BEFORE BUILDING=====================
println $NC "Code generating begin"
CUR_PWD=`pwd`
cd Tools/Commander/src/
python3 gen.py
cd $CUR_PWD
#Generate source code for Audio Service
cd Services/AudioSrv/AudioServiceInterface
mkdir -p inc
make
cd $CUR_PWD
#Generate source code for HMI Service
cd Services/HMISrv/HMIServiceInterface
mkdir -p inc
make
cd $CUR_PWD
#Generate source code for MQTT Service
cd Services/MqttSrv/MqttServiceInterface
mkdir -p inc
make
cd $CUR_PWD
println $NC "Code generating end"
#==================================================================================
println $NC "=====================Build information====================="
println $NC "BUILD_MODE: $BUILD_MODE"
println $NC "APP_NAME: $APP_NAME"
println $NC "FORCE_BUILD: $FORCE_BUILD"
println $NC "TARGET: $TARGET"
println $NC "CUSTOM_ARG_LIST: $CUSTOM_ARG_LIST"
println $NC "BUILD_ARGS: $BUILD_ARGS"
println $NC "==========================================================="
#=================================BUILD============================================
if [ "$APP_NAME" = "" ];then
    println $GREEN "Build all applications"
    cd $OUTPUT_DIR
    cmake .. -DCMAKE_CXX_FLAGS="$BUILD_ARGS" $CMAKE_TOOLCHAIN_ARG $CUSTOM_ARG_LIST
    make -j$N_CPU
else
    println $GREEN "Build $APP_NAME"
    cd $OUTPUT_DIR
    cmake .. -DCMAKE_CXX_FLAGS="$BUILD_ARGS" $CMAKE_TOOLCHAIN_ARG $CUSTOM_ARG_LIST
    make $APP_NAME -j$N_CPU
fi
#Return current directory
cd $CUR_PWD
if [ $TARGET = "pi4" ];then
    println $GREEN "Build servicemanager for aarch64"
    $CROSS_CC -O2 -I Services/servicemanager \
        Services/servicemanager/service_manager.c \
        Services/servicemanager/binder.c \
        -o ${OUTPUT_DIR}servicemanager
fi
#==================================================================================
#=================================GENERATE PACKAGES================================
println $GREEN "Generating packages"
if [ ! -d $PACKAGE_DIR ];then
    println $GREEN "Creating output directory at $PACKAGE_DIR"
    mkdir -p $PACKAGE_DIR
fi
println $GREEN "Copying files to $PACKAGE_DIR"
cp ${OUTPUT_DIR}Apps/EcallApp/ECallApp $PACKAGE_DIR
cp ${OUTPUT_DIR}Services/AudioSrv/AudioMgrSrv/AudioMgrSrv $PACKAGE_DIR
cp ${OUTPUT_DIR}Services/AudioSrv/AudioMgrSrv/AudioMgrSrv $PACKAGE_DIR
cp ${OUTPUT_DIR}Services/HMISrv/HMIMgrSrv/HMIMgrSrv $PACKAGE_DIR
cp ${OUTPUT_DIR}Services/MqttSrv/MqttMgrSrv/MqttMgrSrv $PACKAGE_DIR
if [ $TARGET = "pi4" ];then
    cp ${OUTPUT_DIR}servicemanager $PACKAGE_DIR
    cp ${OUTPUT_DIR}Tools/Commander/commander $PACKAGE_DIR
    find ${OUTPUT_DIR} -path ${PACKAGE_DIR%/} -prune -o -name "*.so" -type f -exec cp {} $PACKAGE_DIR \;
fi
#==================================================================================