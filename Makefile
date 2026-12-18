CXX ?= g++
CXXFLAGS ?= -O2
QT := Qt6Widgets Qt6Concurrent
COMPILE = $(CXX) -std=c++17 -Wall -Wextra -fPIC $(CXXFLAGS) $(shell pkg-config --cflags $(QT)) -Isrc
LIBS = $(shell pkg-config --libs $(QT))
OBJECTS = build/window.o build/formatting.o build/tabs.o build/search.o build/controls.o build/settings.o build/session.o build/storage.o

.PHONY: all clean test package
all: build/notzy

build:
	mkdir -p build

build/%.o: src/%.cpp | build
	$(COMPILE) -MMD -MP -c $< -o $@

build/probe.o: tests/probe.cpp | build
	$(COMPILE) -MMD -MP -c $< -o $@

build/notzy: $(OBJECTS) build/main.o
	$(CXX) $^ $(LIBS) -o $@

build/probe: $(OBJECTS) build/probe.o
	$(CXX) $^ $(LIBS) -o $@

test: build/notzy build/probe
	QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 ./build/probe
	python3 -B tests/integration.py

package: build/notzy
	mkdir -p build/package/notzy/build build/package/notzy/tools
	cp build/notzy build/package/notzy/build/
	cp tools/upgrade.py build/package/notzy/tools/
	cp install.sh uninstall.sh notzy.svg notzy.desktop README.md LICENSE build/package/notzy/
	tar -czf build/notzy-linux-$(shell uname -m).tar.gz -C build/package notzy

clean:
	rm -rf build

-include build/*.d
