CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -pthread -g
INCLUDES = -Iinc -I../Logger/inc
SOURCES = Example/TestTimerHandler.cpp src/TimerHandler.cpp ../Logger/src/Logger.cpp
TARGET = Example/TestTimerHandler

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCES) -o $@

clean:
	rm -f $(TARGET)
