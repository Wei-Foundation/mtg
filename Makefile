# SPDX-License-Identifier: GPL-3.0-only
# Module Target Generator (MTG) 构建脚本。

CXX      ?= g++
CPPFLAGS ?=
CXXFLAGS ?= -std=c++26 -O3

SRC := src/main.cpp

ifeq ($(OS),Windows_NT)
# MinGW ld 默认把当前时间写进 COFF 头，同源码两次构建字节不同。
# --no-insert-timestamp 把该字段置 0，让编译器自身也可复现构建。
LDFLAGS  ?= -Wl,--no-insert-timestamp
TARGET  := mtg.exe
RM      := del /Q
ERRNULL := 2>nul
RUN     := $(TARGET)
else
LDFLAGS  ?=
TARGET  := mtg
RM      := rm -f
ERRNULL := 2>/dev/null
RUN     := ./$(TARGET)
endif

.PHONY: all check emit-check bootstrap-check bootstrap-fixpoint clean

all: $(TARGET)

$(TARGET): $(SRC) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $@ $< $(LDFLAGS)

check: $(TARGET)
	$(RUN) --version

# Windows only: regression for do.emit:: line-break markers.
emit-check: $(TARGET)
	powershell -NoProfile -ExecutionPolicy Bypass -File tests/emit/run.ps1

# Windows only: run the 10 bootstrap subset acceptance programs with stage0.
bootstrap-check: $(TARGET)
	powershell -NoProfile -ExecutionPolicy Bypass -File tests/bootstrap/run.ps1

# Windows only: stage0 -> stage1 -> stage2 -> stage3, require stage2 == stage3.
bootstrap-fixpoint: $(TARGET)
	powershell -NoProfile -ExecutionPolicy Bypass -File tests/bootstrap/fixpoint.ps1

clean:
	-@$(RM) mtg $(ERRNULL)
	-@$(RM) mtg.exe $(ERRNULL)
