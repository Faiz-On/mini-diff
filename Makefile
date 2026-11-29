CXX ?= g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra
all: mydiff tests
mydiff: main.cpp diff.hpp
	$(CXX) $(CXXFLAGS) main.cpp -o mydiff
tests: tests.cpp diff.hpp
	$(CXX) $(CXXFLAGS) tests.cpp -o tests
test: tests
	./tests bench
clean:
	rm -f mydiff tests
