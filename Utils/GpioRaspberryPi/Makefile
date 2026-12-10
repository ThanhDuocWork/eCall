CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -pthread -g
INCLUDES = -Iinc -I../Logger/inc
SOURCES = Example/TestGpio.cpp src/gpioRaspberryPi.cpp ../Logger/src/Logger.cpp
TARGET = Example/TestGpio

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCES) -o $@

clean:
	rm -f $(TARGET)
