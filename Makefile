# DaHood Macro - build (MinGW-w64 g++ + mingw32-make)
CXX := g++
COMMON_FLAGS := -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE
APP_FLAGS := $(COMMON_FLAGS) -municode -mwindows -static -static-libgcc -static-libstdc++
TEST_FLAGS := $(COMMON_FLAGS) -static -static-libgcc -static-libstdc++

APP_SRC := src/macro_core.cpp src/macro_engine.cpp src/config_io.cpp src/win_input.cpp src/app_win32.cpp
APP_RES := src/app_res.o
CORE_SRC := src/macro_core.cpp src/macro_engine.cpp src/config_io.cpp src/win_input.cpp
APP_HEADERS := $(wildcard src/*.h)
TEST_SRC := tests/test_main.cpp tests/test_core.cpp tests/test_config_io.cpp tests/test_engine.cpp tests/test_win_input.cpp

.PHONY: all test smoke clean

all: DaHoodMacro.exe

src/app_res.o: src/app.rc assets/logo.ico
	windres src/app.rc -O coff -o $@

DaHoodMacro.exe: $(APP_SRC) $(APP_RES) $(APP_HEADERS)
	$(CXX) $(APP_FLAGS) -o $@ $(APP_SRC) $(APP_RES) -luser32 -lgdi32

tests/run_tests.exe: $(TEST_SRC) $(CORE_SRC) $(APP_HEADERS) tests/test_framework.h
	$(CXX) $(TEST_FLAGS) -o $@ $(TEST_SRC) $(CORE_SRC) -luser32

tests/key_logger.exe: tests/key_logger.cpp
	$(CXX) $(TEST_FLAGS) -o $@ tests/key_logger.cpp -luser32 -lwinmm

tests/DaHoodMacroTest.exe: $(APP_SRC) $(APP_RES) $(APP_HEADERS)
	$(CXX) $(APP_FLAGS) -DDH_TEST_ALLOW_INJECTED -o $@ $(APP_SRC) $(APP_RES) -luser32 -lgdi32

test: tests/run_tests.exe
	tests/run_tests.exe

smoke: tests/key_logger.exe
	powershell -NoProfile -ExecutionPolicy Bypass -File tests/smoke_test.ps1

clean:
	-@powershell -NoProfile -Command "Remove-Item -Force -ErrorAction SilentlyContinue DaHoodMacro.exe, src\app_res.o, tests\*.exe, tests\*.log, tests\*.png"
