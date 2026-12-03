CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2
SRC_LIB  := models.cpp mocks.cpp system.cpp persistence.cpp cli.cpp
OBJ_LIB  := $(SRC_LIB:.cpp=.o)

all: ev_charging tests

ev_charging: main.o $(OBJ_LIB)
	$(CXX) $(CXXFLAGS) -o $@ $^

tests: tests.o models.o mocks.o system.o persistence.o
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp $(wildcard *.h)
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: tests
	./tests

run: ev_charging
	./ev_charging

clean:
	rm -f *.o ev_charging tests

.PHONY: all test run clean
