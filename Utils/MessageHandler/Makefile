CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -pthread -g
INCLUDES = -Iinc -I../Logger/inc
SOURCES = Example/test.cpp src/MessageHandler.cpp ../Logger/src/Logger.cpp
TARGET = test

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCES) -o $@

clean:
	rm -f $(TARGET)
