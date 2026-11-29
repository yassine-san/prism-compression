CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra
all: prism_baseline prism_experimental alternatives frontier measure generate_large
prism_baseline: src/prism_baseline.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
prism_experimental: src/prism_experimental.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
alternatives: src/alternatives.cpp src/prism_experimental.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
measure: src/measure.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
generate_large: src/generate_large.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
clean:
	rm -f prism_baseline prism_experimental alternatives measure generate_large
frontier: src/frontier.cpp src/alternatives.cpp src/prism_experimental.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
