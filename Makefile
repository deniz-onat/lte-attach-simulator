CXX      := clang++
CXXFLAGS := -std=c++20 -Wall -Wextra -O1 -g
SRCS     := $(wildcard *.cpp */*.cpp)
HDRS     := $(wildcard *.hpp */*.hpp)

# ponytail: rebuilds every source on any change; fine at this size,
# switch to per-file objects with -MMD if builds get slow.
sim: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $@

run: sim
	./sim

clean:
	rm -rf sim sim.dSYM

.PHONY: run clean
