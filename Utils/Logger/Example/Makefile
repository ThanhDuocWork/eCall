CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -pthread -g
INCLUDES = -I../inc
SOURCES = TestLogger.cpp ../src/Logger.cpp
TARGET = main

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCES) -o $@

clean:
	rm -f $(TARGET)
