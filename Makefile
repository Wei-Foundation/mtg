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
DF_TEST := tests/defuse_check.exe
MS_TEST := tests/memsafe_check.exe
MD_TEST := tests/modules_check.exe
CG_TEST := tests/cfg_engine_check.exe
else
EC_TEST := tests/error_codes_check
UN_TEST := tests/undeclared_name_check
TN_TEST := tests/type_name_check
CD_TEST := tests/contract_diagnostics_check
LN_TEST := tests/lint_engine_check
RG_TEST := tests/range_engine_check
DF_TEST := tests/defuse_check
MS_TEST := tests/memsafe_check
MD_TEST := tests/modules_check
CG_TEST := tests/cfg_engine_check
endif

.PHONY: all check test bench clean syntax fast release cli-check cli-options-check check-command-check fmt-command-check tokens-command-check outline-command-check error-codes-check undeclared-name-check type-name-check contract-diagnostics-check lint-engine-check range-engine-check defuse-check memsafe-check modules-check cfg-engine-check

all: $(TARGET)

$(TARGET): $(SRC) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $@ $< $(LDFLAGS)

check: $(TARGET)
	$(RUN) --version

# ── 编译耗时分层（本项目单文件 4.8 万行，实测数据）────────────────────
# syntax：只跑前端语义分析，-fsyntax-only，约 90 秒。
#   改完代码先用它验证"能不能编过"，不要在 6 分钟的全量构建上试错。
#   注意它不产出任何文件，只用于快速失败。
# fast：-O0 完整构建，约 5~6 分钟，产物 mtg_fast.exe（不覆盖正式 mtg.exe）。
#   功能验证一律用它；只有交付才用 release。
# release：-O3 正式产物。
#
# 为什么没有"真正的增量编译"：C++ 的翻译单元是不可分割的编译单位，
# 单个 main.cpp 里改一行，整个 TU 必须重新做解析 / 实例化 / 展开 / 分配寄存器。
# 实测该文件的耗时分布是 预处理 1.3s + 解析 4.3s，其余约 5 分钟全在模板实例化
# 与 RTL 展开/寄存器分配 —— 也就是说 PCH（预编译头）省不到 2%，ccache 在单
# 文件改动下必然全量失效。能真正缩短反馈环的只有这两级：90 秒的语法门 +
# 一次性的全量构建。
syntax:
	$(CXX) $(CPPFLAGS) -std=c++26 -O0 -w -fsyntax-only $(SRC)

fast: $(SRC)
	$(CXX) $(CPPFLAGS) -std=c++26 -O0 -w -o mtg_fast.exe $(SRC) $(LDFLAGS)

release: $(SRC)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(TARGET) $(SRC) $(LDFLAGS)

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

# 确定性赋值（未初始化变量）：E0325 拒绝 / E0326 告警 / 零误报回归。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
defuse-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(DF_TEST) tests/defuse_check.cpp
	$(DF_TEST) $(RUN)

# 指针生命周期：UAF / 双释放 / 空解引用 / 别名 / 跨函数 / 泄漏告警与零误报。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
memsafe-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(MS_TEST) tests/memsafe_check.cpp
	$(MS_TEST) $(RUN)

# 模块体检：E0330 缺失符号 / E0331 重复导入 / E0332 别名冲突 /
# E0333 未使用导入 / E0334 别名遮蔽，外加选择性导入别名与再导出。
# 纯 C++ 实现，不依赖 Python 或 PowerShell。
modules-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(MD_TEST) tests/modules_check.cpp
	$(MD_TEST) $(RUN)

# cfg 子命令：真实 AST → CFG → 支配边界 / SSA φ / 自然循环 / 圈复杂度 /
# 调用图 SCC，14 条 C1001..C1014 诊断与参数校验回归。纯 C++ 实现。
cfg-engine-check: $(TARGET)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $(CG_TEST) tests/cfg_engine_check.cpp
	$(CG_TEST) $(RUN)

# 全量回归：CLI、统一诊断、错误码手册与三个只读分析器（lint / ranges）。
# 除 cli-check 需要 Python 外，其余均为纯 C++ 测试程序。
test: check cli-check cli-options-check check-command-check fmt-command-check \
      tokens-command-check outline-command-check error-codes-check \
      undeclared-name-check type-name-check contract-diagnostics-check \
      lint-engine-check range-engine-check defuse-check memsafe-check modules-check cfg-engine-check
	@echo "[test] 全部回归通过"

# 与 rustc 的冷编译 / 产物体积对照，结果写入 bench/RESULTS.*（默认不入库）。
bench: $(TARGET)
	node bench/compare.js

clean:
	-@$(RM) $(MD_TEST) $(ERRNULL)
	-@$(RM) $(MS_TEST) $(ERRNULL)
	-@$(RM) $(DF_TEST) $(ERRNULL)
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
