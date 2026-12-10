CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -pthread -g
INCLUDES = -Iinc -I../TimerHandler/inc -I../GpioRaspberryPi/inc -I../Logger/inc
SOURCES = Example/TestLedHandle.cpp src/LedHandle.cpp ../TimerHandler/src/TimerHandler.cpp ../GpioRaspberryPi/src/gpioRaspberryPi.cpp ../Logger/src/Logger.cpp
TARGET = Example/TestLedHandle

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCES) -o $@

clean:
	rm -f $(TARGET)
