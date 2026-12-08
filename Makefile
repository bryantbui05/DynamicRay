CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -Wpedantic -fopenmp -ffp-contract=off
CORE_HEADERS = src/core.hpp src/coastal.hpp
RENDER_HEADERS = $(CORE_HEADERS) src/coastal_asset.hpp src/backend.hpp
.PHONY: all test clean
all: build/dynamicray
build/dynamicray: src/main.cpp $(RENDER_HEADERS) src/gpu_stub.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) src/main.cpp src/gpu_stub.cpp -pthread -o $@
build/core_tests: tests/core_tests.cpp $(CORE_HEADERS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc tests/core_tests.cpp -o $@
test: all build/core_tests
	./build/core_tests
	python3 tests/integration.py ./build/dynamicray
clean:
	rm -rf build

# Test-only CPU stand-in for CUDA: validates scheduling, NOT GPU execution.
.PHONY: scheduler-test
scheduler-test: build/scheduler_test build/queue_tests
	./build/queue_tests
	python3 scripts/validate_gpu.py --exe build/scheduler_test
	python3 tests/scheduler_integration.py build/scheduler_test
build/scheduler_test: src/main.cpp $(RENDER_HEADERS) tests/mock_gpu.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc src/main.cpp tests/mock_gpu.cpp -pthread -o $@

build/queue_tests: tests/queue_tests.cpp src/main.cpp $(RENDER_HEADERS) src/gpu_stub.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc tests/queue_tests.cpp src/gpu_stub.cpp -pthread -o $@

.PHONY: hip
hip:
	python3 scripts/build_amd.py
