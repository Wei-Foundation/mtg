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

ifeq ($(OS),Windows_NT)
CLI_TEST := tests/cli_options_check.exe
CHECK_TEST := tests/check_command_check.exe
FMT_TEST := tests/fmt_command_check.exe
TOK_TEST := tests/tokens_command_check.exe
OL_TEST := tests/outline_command_check.exe
else
CLI_TEST := tests/cli_options_check
CHECK_TEST := tests/check_command_check
FMT_TEST := tests/fmt_command_check
TOK_TEST := tests/tokens_command_check
OL_TEST := tests/outline_command_check
endif

ifeq ($(OS),Windows_NT)
EC_TEST := tests/error_codes_check.exe
UN_TEST := tests/undeclared_name_check.exe
TN_TEST := tests/type_name_check.exe
CD_TEST := tests/contract_diagnostics_check.exe
LN_TEST := tests/lint_engine_check.exe
RG_TEST := tests/range_engine_check.exe
else
EC_TEST := tests/error_codes_check
UN_TEST := tests/undeclared_name_check
TN_TEST := tests/type_name_check
CD_TEST := tests/contract_diagnostics_check
LN_TEST := tests/lint_engine_check
RG_TEST := tests/range_engine_check
endif

.PHONY: all check clean cli-check cli-options-check check-command-check fmt-command-check tokens-command-check outline-command-check error-codes-check undeclared-name-check type-name-check contract-diagnostics-check lint-engine-check range-engine-check

all: $(TARGET)

$(TARGET): $(SRC) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $@ $< $(LDFLAGS)

check: $(TARGET)
	$(RUN) --version

# CLI 用法冒烟：帮助子命令、参数校验与显式目标平台。
cli-check: $(TARGET)
	python tests/cli_smoke.py

# CLI 选项校验：未知选项、拼写建议、缺值参数、多余位置参数与白名单回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
cli-options-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(CLI_TEST) tests/cli_options_check.cpp
	$(CLI_TEST) $(RUN)

# check 子命令：只读前端检查、JSON 诊断、选项白名单与零副作用回归。
check-command-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(CHECK_TEST) tests/check_command_check.cpp
	$(CHECK_TEST) $(RUN)

# fmt 子命令：格式化、幂等、只读默认、显式写回与参数校验回归。
fmt-command-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(FMT_TEST) tests/fmt_command_check.cpp
	$(FMT_TEST) $(RUN)

# tokens 子命令：词法可视化、JSON 结构、类型统计、方言与参数校验回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
tokens-command-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(TOK_TEST) tests/tokens_command_check.cpp
	$(TOK_TEST) $(RUN)

# outline 子命令：符号大纲、函数签名、JSON 结构、语法错误与只读性回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
outline-command-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(OL_TEST) tests/outline_command_check.cpp
	$(OL_TEST) $(RUN)

# 错误码手册完整性：发射码清单与 codeBook 是否一一对应、补录码可 explain。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
error-codes-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(EC_TEST) tests/error_codes_check.cpp
	$(EC_TEST) $(RUN)

# 未声明名字富诊断：四条出口统一 E0425、分级拼写建议、源码标注与 JSON 回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
undeclared-name-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(UN_TEST) tests/undeclared_name_check.cpp
	$(UN_TEST) $(RUN)

# 找不到类型 E0412：parser / TypeChecker 两条路径同码、拼写候选与手册同步。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
type-name-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(TN_TEST) tests/type_name_check.cpp
	$(TN_TEST) $(RUN)

# 模块契约诊断：E0413、impl 行锚点、重复 impl 与多目标歧义回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
contract-diagnostics-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(CD_TEST) tests/contract_diagnostics_check.cpp
	$(CD_TEST) $(RUN)

# lint 子命令：规则目录、定位、抑制、JSON、只读性与参数校验回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
lint-engine-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(LN_TEST) tests/lint_engine_check.cpp
	$(LN_TEST) $(RUN)

# ranges 子命令：区间格运算、溢出/除零/断言证明、只读性与参数校验回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
range-engine-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(RG_TEST) tests/range_engine_check.cpp
	$(RG_TEST) $(RUN)

clean:
	-@$(RM) $(LN_TEST) $(ERRNULL)
	-@$(RM) $(RG_TEST) $(ERRNULL)
	-@$(RM) $(EC_TEST) $(ERRNULL)
	-@$(RM) $(CLI_TEST) $(ERRNULL)
	-@$(RM) $(CHECK_TEST) $(ERRNULL)
	-@$(RM) $(FMT_TEST) $(ERRNULL)
	-@$(RM) $(TOK_TEST) $(ERRNULL)
	-@$(RM) $(OL_TEST) $(ERRNULL)
	-@$(RM) $(UN_TEST) $(ERRNULL)
	-@$(RM) $(TN_TEST) $(ERRNULL)
	-@$(RM) $(CD_TEST) $(ERRNULL)
	-@$(RM) $(CHECK_TEST) $(ERRNULL)
	-@$(RM) mtg $(ERRNULL)
	-@$(RM) mtg.exe $(ERRNULL)
