CXX := g++

.PHONY: all clean

all: orig-O0 orig-O3

orig-O0: src/loganalyze.cpp
	$(CXX) src/loganalyze.cpp -o orig-O0

orig-O3: src/loganalyze.cpp
	$(CXX) -O3 src/loganalyze.cpp -o orig-O3

clean:
	rm -f orig-O0 orig-O3
