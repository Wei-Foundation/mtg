/* SPDX-License-Identifier: GPL-3.0-only
 * ══════════════════════════════════════════════════════════════════════════
 *  wei::spec —— 双轨特化模型 · 阶段 1（AOT 轨的分层特化核心）
 * ══════════════════════════════════════════════════════════════════════════
 *  设计目标（见 BEYOND-RUST.md 与架构升级蓝图）：
 *    把原本内联在 wei::mono 里的"摘模板 → 替换类型 → 实例化"拆成三层可组合
 *    结构，为后续 AOT + JIT 双轨铺路：
 *
 *      层 1  TemplateRegistry  模板注册表（保留模板 AST，不展开）
 *      层 2  Specializer       特化器（输入模板 AST + 实参，输出**新 AST**）
 *      层 3  SpecCache         特化缓存（key = 模板 id + 形状签名 + 值签名 + 代际）
 *
 *  阶段 1 的边界（硬性，避免越界引入风险）：
 *    · Specializer 输出的是 FuncDecl（新 AST），**不是机器码**；机器码仍由
 *      NativeGen 发射。特化 AST 可 dump 成 Wei27 源码供人工对比（验收手段）。
 *    · IfStmt::branch_kind 只打标记、不删分支；后端阶段 1 忽略它，阶段 2 才
 *      据此做跳板补丁。因此本阶段对既有 codegen **零行为改动**。
 *    · 不引入 JIT、不 mprotect、不写可执行内存。JIT 轨是阶段 3 的事，且与
 *      BEYOND-RUST.md P3"不做 JIT"的现行决策冲突，落地前需另行评审。
 *
 *  本头文件依赖 main.cpp 中先行定义的 wei::ast / wei::mono 设施，故在
 *  wei::mono 命名空间闭合之后 #include。复用既有 AST 遍历器与类型替换器，
 *  不重复造遍历轮子。
 * ══════════════════════════════════════════════════════════════════════════ */
#pragma once

#include <list>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

/* 类型编号函数 weiTypeCodeOf 定义在后端段的匿名命名空间内（NativeGen 之前）。
   同一 TU 的匿名命名空间块指向同一唯一命名空间，故在此用匿名命名空间前向
   声明即可与后方定义匹配，使 ShapeSig 复用同一套基础类型编码，避免两处不一致。 */
namespace { static int64_t weiTypeCodeOf(const std::string& t); }

namespace wei::spec {

using namespace wei::ast;

/* 前向声明：dump 定义在本头文件末尾，TemplateRegistry::registerTemplate 先用。 */
inline std::string dumpFuncAsWei(const FuncDecl& f);

/* ── 小工具：FNV-1a 64 位哈希 ─────────────────────────────────────────────── */
inline uint64_t fnv1a(const std::string& s) {
	uint64_t h = 1469598103934665603ull;
	for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
	return h;
}
inline uint64_t hashMix(uint64_t a, uint64_t b) {
	/* splitmix64 风格的混合，用于把多个字段拼成一个签名哈希 */
	a ^= b + 0x9e3779b97f4a7c15ull + (a << 6) + (a >> 2);
	return a;
}

/* 轻量结构化指纹：复用 mono 的 AST 遍历器直接混合节点类型与关键字段，
   **不做任何字符串渲染/分配**。取代早期用 dumpFuncAsWei 全量渲染源码再哈希
   的做法——后者为每个模板构建 ostringstream（缩进、整数格式化），纯属浪费。
   用途是热重载缓存失效的启发式指纹，非正确性关键，故节点类型用 sizeof 做廉价标签。 */
inline uint64_t hashFuncStructural(const FuncDecl& f) {
	uint64_t h = fnv1a(f.name);
	h = hashMix(h, fnv1a(f.ret_type));
	for (const auto& p : f.params) { h = hashMix(h, fnv1a(p.name)); h = hashMix(h, fnv1a(p.type)); }
	for (const auto& tp : f.type_params) h = hashMix(h, fnv1a(tp));
	wei::mono::ExprFn ef = [&](Expr& e) {
		std::visit([&](auto& n) {
			using T = std::decay_t<decltype(n)>;
			h = hashMix(h, sizeof(T));
			if constexpr (std::is_same_v<T, IntLit>) h = hashMix(h, static_cast<uint64_t>(n.value));
			else if constexpr (std::is_same_v<T, DoubleLit>) h = hashMix(h, fnv1a(std::to_string(n.value)));
			else if constexpr (std::is_same_v<T, BoolLit>) h = hashMix(h, n.value ? 1u : 0u);
			else if constexpr (std::is_same_v<T, StrLit>) h = hashMix(h, fnv1a(n.value));
			else if constexpr (std::is_same_v<T, Ident>) h = hashMix(h, fnv1a(n.name));
			else if constexpr (std::is_same_v<T, Binary>) h = hashMix(h, fnv1a(n.op));
			else if constexpr (std::is_same_v<T, Unary>) h = hashMix(h, fnv1a(n.op));
			else if constexpr (std::is_same_v<T, Call>) h = hashMix(h, fnv1a(n.callee));
		}, e);
	};
	wei::mono::StmtFn sf = [&](Stmt& s) {
		std::visit([&](auto& n) {
			using T = std::decay_t<decltype(n)>;
			h = hashMix(h, sizeof(T) + 1);
			if constexpr (std::is_same_v<T, VarDecl>) { h = hashMix(h, fnv1a(n.name)); h = hashMix(h, fnv1a(n.type)); }
			else if constexpr (std::is_same_v<T, IfStmt>) h = hashMix(h, static_cast<uint64_t>(n.branch_kind));
		}, s);
	};
	wei::mono::walkStmts(const_cast<std::vector<Stmt>&>(f.body), sf, ef);
	return h;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  层 1 · TemplateRegistry —— 模板注册表
 * ══════════════════════════════════════════════════════════════════════════ */

struct TypeParam  { std::string name; };                 /* 类型形参 <T>      */
struct ValueParam { std::string name; std::string type; }; /* 值形参 <N: int> */

/* 编译期常量值（值形参折叠用）。阶段 1 只支持小整数与布尔。 */
struct ConstValue {
	enum Kind { Int, Bool } kind = Int;
	int64_t i = 0;
	bool b = false;
	static ConstValue ofInt(int64_t v)  { ConstValue c; c.kind = Int;  c.i = v; return c; }
	static ConstValue ofBool(bool v)    { ConstValue c; c.kind = Bool; c.b = v; return c; }
	std::string str() const { return kind == Int ? std::to_string(i) : (b ? "true" : "false"); }
};

struct TemplateDecl {
	std::string qualname;                  /* "Mod::f" 或裸名 "f"             */
	std::vector<TypeParam>  params;        /* 类型形参                        */
	std::vector<ValueParam> value_params;  /* 值形参（阶段 1 解析器尚未产出） */
	const FuncDecl* body = nullptr;        /* 模板体 AST（不展开，只读引用）  */
	uint64_t body_hash = 0;                /* 结构哈希，热重载/缓存失效用     */
	uint64_t template_id = 0;              /* qualname 哈希，SpecKey 用       */
};

struct TemplateRegistry {
	std::map<std::string, TemplateDecl> templates;  /* qualname -> 模板 */
	uint64_t gen = 0;                               /* 代际计数器，热重载 ++ */

	/* 注册一个模板。body 指向 mono::store 中稳定存放的 FuncDecl。 */
	void registerTemplate(const std::string& qualname, const FuncDecl& body) {
		TemplateDecl td;
		td.qualname = qualname;
		for (const auto& tp : body.type_params) td.params.push_back({tp});
		for (const auto& vp : body.value_params) td.value_params.push_back({vp.name, vp.type});
		td.body = &body;
		td.template_id = fnv1a(qualname);
		td.body_hash = hashFuncStructural(body);  /* 轻量结构化指纹，零字符串渲染 */
		templates[qualname] = td;
	}
	const TemplateDecl* find(const std::string& qualname) const {
		auto it = templates.find(qualname);
		return it == templates.end() ? nullptr : &it->second;
	}
	void bumpGen() { ++gen; }   /* 热重载：模板体变更后代际自增，旧缓存自然失配 */
	size_t size() const { return templates.size(); }
};

/* ══════════════════════════════════════════════════════════════════════════
 *  形状签名 ShapeSig —— 结构共享，不递归重算
 * ══════════════════════════════════════════════════════════════════════════
 *  基础类型直接用 weiTypeCodeOf 的整数编码；复合类型
 *  shape_id = hash(ctor_id, child_shape_ids...)，每个类型节点只算一次（memo）。 */

struct ShapeSig {
	uint64_t hash = 0;
	std::vector<uint64_t> components;   /* 分解后的 shape_id，用于碰撞校验 */
	bool operator==(const ShapeSig& o) const {
		return hash == o.hash && components == o.components;
	}
};

/* 解析 "ctor<a, b>" 形态的复合类型名；非复合返回 false。 */
inline bool splitComposite(const std::string& t, std::string& ctor,
                           std::vector<std::string>& children) {
	auto lt = t.find('<');
	if (lt == std::string::npos || t.back() != '>') return false;
	ctor = t.substr(0, lt);
	std::string inner = t.substr(lt + 1, t.size() - lt - 2);
	/* 按顶层逗号切分（考虑嵌套 <>） */
	int depth = 0; std::string cur;
	for (char c : inner) {
		if (c == '<') depth++;
		if (c == '>') depth--;
		if (c == ',' && depth == 0) { children.push_back(cur); cur.clear(); }
		else cur += c;
	}
	if (!cur.empty()) children.push_back(cur);
	return true;
}

inline ShapeSig shapeSigOf(const std::string& type,
                           std::map<std::string, ShapeSig>& memo) {
	auto it = memo.find(type);
	if (it != memo.end()) return it->second;   /* 结构共享：命中即返回 */
	ShapeSig sig;
	std::string ctor; std::vector<std::string> children;
	if (splitComposite(type, ctor, children)) {
		uint64_t ctor_id = fnv1a(ctor);
		sig.components.push_back(ctor_id);
		uint64_t h = ctor_id;
		for (const auto& ch : children) {
			ShapeSig cs = shapeSigOf(ch, memo);   /* 子节点各自只算一次 */
			sig.components.push_back(cs.hash);
			h = hashMix(h, cs.hash);
		}
		sig.hash = h;
	} else {
		int64_t code = weiTypeCodeOf(type);
		/* 未知类型（code==0 且非 omni）用名字哈希，避免与 omni 混淆 */
		uint64_t base = (code != 0 || type == "omni" || type == "万能")
		                  ? static_cast<uint64_t>(code) : fnv1a(type);
		sig.hash = base;
		sig.components.push_back(base);
	}
	memo[type] = sig;
	return sig;
}

/* ══════════════════════════════════════════════════════════════════════════
 *  层 3 · SpecKey / SpecCache —— 特化缓存（阶段 1 骨架，逻辑完整，未接 codegen）
 * ══════════════════════════════════════════════════════════════════════════ */

struct SpecKey {
	uint64_t template_id = 0;   /* 模板 qualname 哈希          */
	ShapeSig type_sig;          /* 类型实参的形状签名          */
	uint64_t value_sig = 0;     /* 值实参哈希（小整数/布尔）   */
	uint64_t tmpl_gen = 0;      /* 模板代际，热重载时失配      */
	bool operator==(const SpecKey& o) const {
		return template_id == o.template_id && type_sig == o.type_sig
		    && value_sig == o.value_sig && tmpl_gen == o.tmpl_gen;
	}
};

struct SpecKeyHash {
	size_t operator()(const SpecKey& k) const {
		uint64_t h = k.template_id;
		h = hashMix(h, k.type_sig.hash);
		h = hashMix(h, k.value_sig);
		h = hashMix(h, k.tmpl_gen);
		return static_cast<size_t>(h);
	}
};

/* 机器码块的不透明占位：阶段 2/3 才由 NativeGen / JIT 填充真实代码与重定位。 */
struct NativeCodeBlock {
	void* code = nullptr;
	size_t size = 0;
	uint64_t template_id = 0;
};

struct SpecCache {
	std::unordered_map<SpecKey, NativeCodeBlock*, SpecKeyHash> cache;
	std::list<SpecKey> lru;             /*  front = 最近使用 */
	size_t capacity = 1024;
	uint64_t hits = 0, misses = 0, evictions = 0;

	NativeCodeBlock* lookup(const SpecKey& k) {
		auto it = cache.find(k);
		if (it == cache.end()) { ++misses; return nullptr; }
		++hits;
		lru.remove(k);
		lru.push_front(k);
		return it->second;
	}
	void insert(const SpecKey& k, NativeCodeBlock* block) {
		if (cache.count(k)) { cache[k] = block; lru.remove(k); lru.push_front(k); return; }
		cache[k] = block;
		lru.push_front(k);
		while (cache.size() > capacity && !lru.empty()) {
			SpecKey old = lru.back(); lru.pop_back();
			cache.erase(old);
			++evictions;
		}
	}
	/* 按模板批量失效（热重载）：代际失配也能兜底，这里提供显式清除入口。 */
	void invalidateByTemplate(uint64_t template_id) {
		for (auto it = cache.begin(); it != cache.end();) {
			if (it->first.template_id == template_id) {
				lru.remove(it->first);
				it = cache.erase(it);
			} else ++it;
		}
	}
	size_t size() const { return cache.size(); }
};

/* ══════════════════════════════════════════════════════════════════════════
 *  层 2 · Specializer —— 特化器（独立 pass，输出新 AST）
 * ══════════════════════════════════════════════════════════════════════════ */

struct SpecializeContext {
	const TemplateDecl* tmpl = nullptr;
	std::vector<std::string> type_args;    /* 类型实参 */
	std::vector<ConstValue> value_args;    /* 值实参   */
	uint64_t gen = 0;                      /* 特化时模板的代际 */
};

struct Specializer {
	/* 输入：模板 AST + 实参；输出：特化后的 FuncDecl（新 AST，不改模板）。
	   变换顺序：类型形参替换 → 值常量传播 → 类型分支打标记。 */
	FuncDecl specialize(const SpecializeContext& ctx) {
		FuncDecl inst = wei::mono::cloneFunc(*ctx.tmpl->body);
		std::map<std::string, std::string> tm;
		for (size_t i = 0; i < ctx.tmpl->params.size() && i < ctx.type_args.size(); i++)
			tm[ctx.tmpl->params[i].name] = ctx.type_args[i];
		substTypeParams(inst, tm);

		std::map<std::string, ConstValue> vm;
		for (size_t i = 0; i < ctx.tmpl->value_params.size() && i < ctx.value_args.size(); i++)
			vm[ctx.tmpl->value_params[i].name] = ctx.value_args[i];
		propagateConstants(inst, vm);

		std::set<std::string> tpnames;
		for (const auto& p : ctx.tmpl->params) tpnames.insert(p.name);
		markTypeBranches(inst, tpnames, tm);

		inst.type_params.clear();   /* 实例不再是模板 */
		return inst;
	}

	/* 类型形参替换：复用 mono::Subst，保证与既有单态化逐字节一致（零回归）。 */
	void substTypeParams(FuncDecl& f, const std::map<std::string, std::string>& m) {
		wei::mono::Subst s; s.m = m; s.func(f);
	}

	/* 类型分支解析（阶段 2）：把 cond 为 `T is <type>`（T 是类型形参）的 IfStmt
	   标成 OnTypeParam，据类型实参算出命中分支，并把 cond 解析为常量 BoolLit。
	   解析为常量后，类型检查不再把值位置的 T 当未声明标识符，NativeGen 既有的
	   常量 if 折叠路径（BoolLit cond 只发射命中分支）自然完成折叠——无需新增
	   codegen 路径。原始判定（形参名/目标类型/命中支）保留在注解里供 dump 调试。
	   注：蓝图原设想由 NativeGen 持特化上下文在代码生成期打补丁；此处改在特化期
	   解析为常量 AST，结果等价、风险更低，且特化 AST 仍可 dump 出折叠决策。 */
	void markTypeBranches(FuncDecl& f, const std::set<std::string>& tpnames,
	                      const std::map<std::string, std::string>& typeArgs) {
		wei::mono::StmtFn sf = [&](Stmt& s) {
			auto* ifs = std::get_if<IfStmt>(&s);
			if (!ifs || !ifs->cond) return;
			auto* is = std::get_if<IsExpr>(ifs->cond.get());
			if (!is || !is->arg) return;
			auto* id = std::get_if<Ident>(is->arg.get());
			if (id && tpnames.count(id->name)) {
				ifs->branch_kind = IfStmt::BranchKind::OnTypeParam;
				ifs->type_param_name = id->name;
				ifs->type_branch_want = is->type_name;
				auto it = typeArgs.find(id->name);
				std::string actual = (it == typeArgs.end()) ? std::string() : it->second;
				int taken = (!actual.empty() && weiTypeCodeOf(actual) == weiTypeCodeOf(is->type_name)) ? 1 : 0;
				ifs->type_branch_taken = taken;
				ifs->cond = std::make_unique<Expr>(BoolLit{taken != 0});
			}
		};
		wei::mono::ExprFn ef = [](Expr&) {};
		wei::mono::walkStmts(f.body, sf, ef);
	}

	/* 值常量传播：把值形参标识符替换为字面量。后续常量折叠交给既有
	   wei::midstage::foldProgram，不在此重复实现折叠器。 */
	void propagateConstants(FuncDecl& f, const std::map<std::string, ConstValue>& vm) {
		if (vm.empty()) return;
		wei::mono::ExprFn ef = [&](Expr& e) {
			auto* id = std::get_if<Ident>(&e);
			if (!id) return;
			auto it = vm.find(id->name);
			if (it == vm.end()) return;
			if (it->second.kind == ConstValue::Int) e = IntLit{it->second.i};
			else e = BoolLit{it->second.b};
		};
		wei::mono::StmtFn sf = [](Stmt&) {};
		wei::mono::walkStmts(f.body, sf, ef);
	}
};

/* ══════════════════════════════════════════════════════════════════════════
 *  特化 AST → Wei27 源码 dump（阶段 1 验收手段：人工对比特化结果）
 * ══════════════════════════════════════════════════════════════════════════ */

struct WeiDumper {
	std::ostringstream os;
	int indent = 0;
	void pad() { for (int i = 0; i < indent; i++) os << "    "; }

	void expr(const Expr& e) {
		std::visit([&](const auto& n) {
			using T = std::decay_t<decltype(n)>;
			if constexpr (std::is_same_v<T, IntLit>) os << n.value;
			else if constexpr (std::is_same_v<T, DoubleLit>) os << n.value;
			else if constexpr (std::is_same_v<T, BoolLit>) os << (n.value ? "true" : "false");
			else if constexpr (std::is_same_v<T, StrLit>) os << '"' << n.value << '"';
			else if constexpr (std::is_same_v<T, Ident>) os << n.name;
			else if constexpr (std::is_same_v<T, Binary>) {
				os << '('; if (n.lhs) expr(*n.lhs); os << ' ' << n.op << ' ';
				if (n.rhs) expr(*n.rhs); os << ')';
			}
			else if constexpr (std::is_same_v<T, Unary>) {
				os << n.op; if (n.operand) expr(*n.operand);
			}
			else if constexpr (std::is_same_v<T, Call>) {
				os << n.callee;
				if (!n.type_args.empty()) {
					os << '<';
					for (size_t i = 0; i < n.type_args.size(); i++) { if (i) os << ", "; os << n.type_args[i]; }
					os << '>';
				}
				os << '(';
				for (size_t i = 0; i < n.args.size(); i++) { if (i) os << ", "; if (n.args[i]) expr(*n.args[i]); }
				os << ')';
				if (n.has_try) os << '?';
			}
			else if constexpr (std::is_same_v<T, IsExpr>) {
				if (n.arg) expr(*n.arg); os << " is " << n.type_name;
			}
			else if constexpr (std::is_same_v<T, IndexExpr>) {
				os << n.name << '['; if (n.idx) expr(*n.idx); os << ']';
			}
			else if constexpr (std::is_same_v<T, CastExpr>) {
				os << '(' << n.type << ')'; if (n.value) expr(*n.value);
			}
			else if constexpr (std::is_same_v<T, Output>) {
				os << "do.emit::";
				for (size_t i = 0; i < n.values.size(); i++) { if (i) os << ", "; if (n.values[i]) expr(*n.values[i]); }
			}
			else os << "<expr>";
		}, e);
	}

	void stmt(const Stmt& s) {
		std::visit([&](const auto& n) {
			using T = std::decay_t<decltype(n)>;
			if constexpr (std::is_same_v<T, VarDecl>) {
				pad(); os << "create." << (n.type.empty() ? "auto" : n.type) << ' ' << n.name;
				if (n.init) { os << " = "; expr(*n.init); }
				os << ";\n";
			}
			else if constexpr (std::is_same_v<T, ReturnStmt>) {
				pad(); os << "return"; if (n.value) { os << ' '; expr(*n.value); } os << ";\n";
			}
			else if constexpr (std::is_same_v<T, ExprStmt>) {
				pad(); if (n.expr) expr(*n.expr); os << ";\n";
			}
			else if constexpr (std::is_same_v<T, AssignStmt>) {
				pad(); os << n.name << " = "; if (n.value) expr(*n.value); os << ";\n";
			}
			else if constexpr (std::is_same_v<T, IfStmt>) {
				pad(); os << "if ("; if (n.cond) expr(*n.cond); os << ") {";
				if (n.branch_kind == IfStmt::BranchKind::OnTypeParam)
					os << "  /* [spec] " << n.type_param_name << " is " << n.type_branch_want
					   << " -> " << (n.type_branch_taken == 1 ? "then" : "else") << " */";
				else if (n.branch_kind == IfStmt::BranchKind::OnValueParam)
					os << "  /* [spec] OnValueParam " << n.type_param_name << " */";
				os << '\n';
				indent++; for (const auto& b : n.then_body) stmt(b); indent--;
				if (!n.else_body.empty()) {
					pad(); os << "} else {\n";
					indent++; for (const auto& b : n.else_body) stmt(b); indent--;
				}
				pad(); os << "}\n";
			}
			else if constexpr (std::is_same_v<T, Block>) {
				for (const auto& b : n.stmts) stmt(b);
			}
			else if constexpr (std::is_same_v<T, WhileStmt>) {
				pad(); os << "while ("; if (n.cond) expr(*n.cond); os << ") {\n";
				indent++; for (const auto& b : n.body) stmt(b); indent--;
				pad(); os << "}\n";
			}
			else if constexpr (std::is_same_v<T, ForStmt>) {
				pad(); os << "for (...) {\n";
				indent++; for (const auto& b : n.body) stmt(b); indent--;
				pad(); os << "}\n";
			}
			else { pad(); os << "<stmt>\n"; }
		}, s);
	}
};

/* 把 FuncDecl 渲染成 Wei27 源码（含模块限定名与特化注解）。 */
inline std::string dumpFuncAsWei(const FuncDecl& f) {
	WeiDumper d;
	d.os << "create.mod " << f.name;
	if (!f.type_params.empty()) {
		d.os << '<';
		for (size_t i = 0; i < f.type_params.size(); i++) { if (i) d.os << ", "; d.os << f.type_params[i]; }
		d.os << '>';
	}
	d.os << '(';
	for (size_t i = 0; i < f.params.size(); i++) {
		if (i) d.os << ", ";
		d.os << f.params[i].type << ' ' << f.params[i].name;
	}
	d.os << ')';
	if (!f.ret_type.empty()) d.os << '.' << f.ret_type;
	d.os << " {\n";
	d.indent = 1;
	for (const auto& s : f.body) d.stmt(s);
	d.os << "}\n";
	return d.os.str();
}

/* ══════════════════════════════════════════════════════════════════════════
 *  接入 wei::mono —— 安装特化钩子，使单态化走分层特化路径
 * ══════════════════════════════════════════════════════════════════════════
 *  全局注册表 / 缓存随编译器进程存活。SpecCache 在阶段 1 真实参与键控与
 *  命中统计（key = 模板 id + 类型形状签名 + 值签名 + 代际），但缓存载荷
 *  NativeCodeBlock 尚不含机器码——native 特化与 mprotect 是阶段 2/3 的事。
 *  这里如实记录"已特化"占位块，验证的是缓存键控/LRU/失效逻辑本身。 */

inline TemplateRegistry g_registry;
inline SpecCache g_cache;
inline std::vector<std::unique_ptr<NativeCodeBlock>> g_cacheArena;  /* 拥有占位块 */
inline uint64_t g_specCount = 0;

/* 钩子：与 wei::mono::SpecFn 签名一致。模板 tf 来自 mono::store（稳定存放）。 */
inline FuncDecl specHook(const FuncDecl& tf, const std::map<std::string, std::string>& m,
                         const std::vector<int64_t>& vargs) {
	if (!g_registry.find(tf.name)) g_registry.registerTemplate(tf.name, tf);
	const TemplateDecl* td = g_registry.find(tf.name);

	SpecializeContext ctx;
	ctx.tmpl = td;
	ctx.gen = g_registry.gen;
	for (const auto& p : td->params) {
		auto it = m.find(p.name);
		ctx.type_args.push_back(it == m.end() ? std::string() : it->second);
	}
	for (size_t i = 0; i < td->value_params.size() && i < vargs.size(); i++)
		ctx.value_args.push_back(ConstValue::ofInt(vargs[i]));

	/* 形状签名键：结构共享 memo 每次特化新建，复合类型子节点只算一次。 */
	SpecKey key;
	key.template_id = td->template_id;
	key.tmpl_gen = g_registry.gen;
	std::map<std::string, ShapeSig> memo;
	for (const auto& ta : ctx.type_args) {
		ShapeSig s = shapeSigOf(ta, memo);
		key.type_sig.hash = hashMix(key.type_sig.hash, s.hash);
		for (auto c : s.components) key.type_sig.components.push_back(c);
	}
	uint64_t vh = 0;
	for (const auto& va : ctx.value_args) vh = hashMix(vh, fnv1a(va.str()));
	key.value_sig = vh;

	if (!g_cache.lookup(key)) {
		auto blk = std::make_unique<NativeCodeBlock>();
		blk->template_id = td->template_id;   /* 阶段 1：仅记录键，载荷留待阶段 2 */
		g_cache.insert(key, blk.get());
		g_cacheArena.push_back(std::move(blk));
	}

	Specializer sp;
	FuncDecl inst = sp.specialize(ctx);
	++g_specCount;
	if (getenv("WEI_SPEC_DUMP")) {
		std::string args;
		for (size_t i = 0; i < ctx.type_args.size(); i++) { if (i) args += ", "; args += ctx.type_args[i]; }
		fprintf(stderr, "[spec] === %s<%s> ===\n%s", tf.name.c_str(), args.c_str(),
		        dumpFuncAsWei(inst).c_str());
	}
	return inst;
}

/* WEI_SPEC_STATS：monomorphize 结束时打印注册表/缓存统计（stderr）。 */
inline void printStats() {
	fprintf(stderr,
	        "[spec] templates=%zu specializations=%llu cache(size=%zu hits=%llu misses=%llu evictions=%llu) gen=%llu\n",
	        g_registry.size(), (unsigned long long)g_specCount, g_cache.size(),
	        (unsigned long long)g_cache.hits, (unsigned long long)g_cache.misses,
	        (unsigned long long)g_cache.evictions, (unsigned long long)g_registry.gen);
}

/* WEI_SPEC_SELFTEST：缓存/签名逻辑自检。正常编译里 mono 用 done 集合去重，
   命中/LRU/失效路径不会被触发，故用独立自检真实验证这些逻辑，而非仅靠断言。 */
inline void selfTest() {
	std::map<std::string, ShapeSig> memo;
	ShapeSig a = shapeSigOf("ptr<int>", memo);
	ShapeSig b = shapeSigOf("ptr<int>", memo);    /* memo 命中，结构共享 */
	ShapeSig c = shapeSigOf("ptr<double>", memo);
	bool sig_ok = (a == b) && !(a == c) && (a.components.size() == 2);

	SpecCache cache; cache.capacity = 2;
	NativeCodeBlock b1, b2, b3;
	SpecKey k1; k1.template_id = 100; k1.type_sig = shapeSigOf("int", memo);
	SpecKey k2; k2.template_id = 100; k2.type_sig = shapeSigOf("double", memo);
	SpecKey k3; k3.template_id = 200; k3.type_sig = shapeSigOf("int", memo);
	cache.insert(k1, &b1);
	cache.insert(k2, &b2);
	bool hit1 = (cache.lookup(k1) == &b1);        /* 命中，k1 提到 LRU 头 */
	cache.insert(k3, &b3);                        /* 超容量 → 淘汰 LRU 尾 k2 */
	bool evicted = (cache.lookup(k2) == nullptr);
	bool hit3 = (cache.lookup(k3) == &b3);
	cache.invalidateByTemplate(100);              /* 清掉 k1，保留 k3(模板200) */
	bool inv = (cache.lookup(k1) == nullptr) && (cache.lookup(k3) == &b3);

	fprintf(stderr,
	        "[spec.selftest] shape_sig=%s cache_hit=%s lru_evict=%s invalidate=%s "
	        "(hits=%llu misses=%llu evictions=%llu)\n",
	        sig_ok ? "OK" : "FAIL", hit1 ? "OK" : "FAIL",
	        evicted ? "OK" : "FAIL", inv ? "OK" : "FAIL",
	        (unsigned long long)cache.hits, (unsigned long long)cache.misses,
	        (unsigned long long)cache.evictions);
}

/* 静态安装：进程启动即把钩子挂到 mono， monomorphize 运行时必然已生效。 */
namespace {
struct HookInstaller {
	HookInstaller() { wei::mono::g_specFn = &specHook; }
};
}
static HookInstaller g_hookInstaller;

}  // namespace wei::spec