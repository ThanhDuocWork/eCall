#Build libUtils
    With the whole project, from the repo root:
    ./build.sh -debug

    Standalone, from the repo root (builds Binder from Services/servicemanager/libs and links the system json-c):
    cmake -S Utils -B /tmp/utils-build
    cmake --build /tmp/utils-build -j$(nproc)

#Build the Example programs (standalone, not part of ./build.sh)
    cd GpioRaspberryPi && make      -> Example/TestGpio
    cd LedHandle && make            -> Example/TestLedHandle
    cd MessageHandler && make       -> test
    cd TimerHandler && make         -> Example/TestTimerHandler
    cd Logger/Example && make       -> main
    Button: see the command in Button/README
    make clean removes the binary.
