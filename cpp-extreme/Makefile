CXX := clang++
CXXFLAGS := -std=c++23 -O3 -march=native -flto=thin -DNDEBUG -Wall -Wextra -pthread

.PHONY: all clean

all: build/loganalyze-cpp

build/loganalyze-cpp: src/main.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) src/main.cpp -o build/loganalyze-cpp

clean:
	rm -rf build
