// SPDX-License-Identifier: GPL-3.0-only
// MTG range proof engine -- compile-time integer interval analysis.
//
// 为什么需要它
// ------------
// MTG 现有的整数溢出策略是"运行时检查 + 报错退出"。这对正确性足够，但对一个
// 以"世界第一编程语言"为目标的编译器来说并不够：真正优秀的编译器应当在编译期
// 就证明哪些算术一定安全，并把证明结果变成诊断、消除和文档，而不是把所有判断
// 都推迟到运行期。
//
// 本引擎在前端 AST / 后端 IR 之外提供一个独立的抽象解释层：
//   * 值域是 64 位有符号整数的区间（闭区间），上下界用 __int128 做中间运算，
//     因此"途中溢出但最终仍在 int64 内"不会被误判；
//   * 支持赋值、条件细化、if/else、while、for 与循环不动点（加宽/收窄）；
//   * 输出稳定 ID 的发现（可能溢出、必然除零、无法证明的断言、不可达分支、
//     移位越界、未初始化读取等），并统计"已证明安全"的表达式数量；
//   * 只读，不改写源文件，不生成可执行文件，不触碰既有编译流水线。
//
// 设计契约
// --------
// 1. 自包含：只依赖 C++ 标准库，可被单文件编译器直接 include。
// 2. 保守：证据不足时给出 Top（未知）而不是猜测；绝不因为分析器自身的精度不足
//    而误报"必然错误"。可能溢出与必然溢出在严重级别上被严格区分。
// 3. 可审计：每个发现带文件/行/列、规则 ID、证据来源与修复建议；JSON 输出可供 CI
//    直接消费。
// 4. 可自检：--self-test 无需外部文件即可验证核心格运算与诊断路径。
//
// 它分析的是"数值行为"这一层，与 lint_engine.h（代码风格与可疑构造）职责不重叠。

#ifndef MTG_RANGE_ENGINE_H
#define MTG_RANGE_ENGINE_H

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace wei_range {

// ---------------------------------------------------------------------------
// 0. 基础类型与宽整数
// ---------------------------------------------------------------------------

using i64 = long long;

static constexpr i64 kI64Min = (std::numeric_limits<i64>::min)();
static constexpr i64 kI64Max = (std::numeric_limits<i64>::max)();

#if defined(__SIZEOF_INT128__)
using wide = __int128;
#else
// 没有原生 128 位整数时退化为 i64：区间运算仍保持保守（越界即 Top），
// 只是中间精度下降。MTG 的 MinGW / GCC / Clang 构建走上面的快路径。
using wide = long long;
#endif

inline bool wideBelowI64(wide v) {
#if defined(__SIZEOF_INT128__)
    return v < static_cast<wide>(kI64Min);
#else
    return false;
#endif
}

inline bool wideAboveI64(wide v) {
#if defined(__SIZEOF_INT128__)
    return v > static_cast<wide>(kI64Max);
#else
    return false;
#endif
}

inline bool wideFitsI64(wide v) {
    return !wideBelowI64(v) && !wideAboveI64(v);
}

inline i64 wideToI64(wide v) {
    if (wideBelowI64(v)) return kI64Min;
    if (wideAboveI64(v)) return kI64Max;
    return static_cast<i64>(v);
}

inline std::string trimCopy(std::string s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string lowerCopy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// 1. 规则目录
// ---------------------------------------------------------------------------

struct Rule {
    const char* id;
    const char* title;
    const char* severity;      // error / warning / note
    const char* rationale;
    const char* suggestion;
    bool enabled_by_default;
};

inline const std::vector<Rule>& ruleCatalogue() {
    static const std::vector<Rule> rules = {
        {"R2001", "整数运算可能溢出",
         "warning",
         "区间上界超过 int64 的可表示范围，该运算在某些输入下会触发运行时溢出检查。",
         "在运算前收紧输入范围，或改用 bigint / 更宽的中间类型。", true},
        {"R2002", "除数可能为零",
         "warning",
         "除式的分母区间包含 0，运行期可能触发除零异常。",
         "在除法前用 if 或 assume 证明分母非零。", true},
        {"R2003", "断言无法证明",
         "note",
         "分析器无法从已有事实推出断言成立；这不等于断言失败，只是缺少证据。",
         "补充 assume、前置条件或把断言写成更具体的不等式。", true},
        {"R2004", "分支不可达",
         "note",
         "条件区间恒为真或恒为假，另一个分支永远不会执行。",
         "删除多余分支，或检查条件是否写反、变量是否被提前覆盖。", true},
        {"R2005", "循环未收敛到有界区间",
         "note",
         "到达迭代上限后区间仍在加宽，循环变量的界无法在编译期确定。",
         "给出显式的循环上界，或用 assume 声明不变量。", true},
        {"R2006", "移位计数可能越界",
         "warning",
         "移位计数区间不在 [0,63] 内，结果由实现定义行为决定。",
         "把移位计数限制在 0..63，或先做模 64 归一化。", true},
        {"R2007", "读取未初始化的整数",
         "warning",
         "变量在被赋值之前参与运算，其值来自未定义状态。",
         "在使用前给出明确的初始值。", true},
        {"R2008", "断言必然失败",
         "error",
         "断言条件区间恒为假，执行到此处必然中断。",
         "修正断言或前置条件。", true},
        {"R2009", "假设与已知事实矛盾",
         "error",
         "assume 的条件在当前区间下恒为假，后续代码不可达。",
         "检查 assume 的符号方向或更早的赋值。", true},
        {"R2010", "表达式结果被截断",
         "note",
         "运算结果超出 int64 后按饱和区间继续分析，后续证明可能偏保守。",
         "拆分表达式，让每一步都落在 int64 内。", false},
        {"R2011", "区间退化为 Bottom",
         "note",
         "条件细化后状态为空，说明该路径在逻辑上不可能到达。",
         "如果这是有意的剪枝，可忽略；否则检查矛盾的前提。", false},
        {"R2012", "证据不足：结果未知",
         "note",
         "表达式依赖外部输入且没有任何假设，结果保持 Top。",
         "对输入加 assume，再重新分析。", false},
    };
    return rules;
}

inline const Rule* findRule(const std::string& id) {
    std::string up = id;
    for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const Rule& r : ruleCatalogue()) {
        if (up == r.id) return &r;
    }
    return nullptr;
}

inline bool ruleEnabledByDefault(const std::string& id) {
    const Rule* r = findRule(id);
    return r && r->enabled_by_default;
}

// ---------------------------------------------------------------------------
// 2. Bound：有界 / ±无穷
// ---------------------------------------------------------------------------

struct Bound {
    bool neg_inf = false;
    bool pos_inf = false;
    i64 v = 0;

    static Bound negInf() {
        Bound b;
        b.neg_inf = true;
        return b;
    }
    static Bound posInf() {
        Bound b;
        b.pos_inf = true;
        return b;
    }
    static Bound finite(i64 x) {
        Bound b;
        b.v = x;
        return b;
    }
    static Bound fromWide(wide x) {
        if (wideBelowI64(x)) return negInf();
        if (wideAboveI64(x)) return posInf();
        return finite(wideToI64(x));
    }

    bool isFinite() const { return !neg_inf && !pos_inf; }
    bool isNegInf() const { return neg_inf; }
    bool isPosInf() const { return pos_inf; }

    // 三值比较：-1 小于，0 相等，1 大于。
    int cmp(const Bound& o) const {
        if (neg_inf || o.pos_inf) return -1;
        if (pos_inf || o.neg_inf) return 1;
        if (v < o.v) return -1;
        if (v > o.v) return 1;
        return 0;
    }

    bool operator<(const Bound& o) const { return cmp(o) < 0; }
    bool operator<=(const Bound& o) const { return cmp(o) <= 0; }
    bool operator>(const Bound& o) const { return cmp(o) > 0; }
    bool operator>=(const Bound& o) const { return cmp(o) >= 0; }
    bool operator==(const Bound& o) const { return cmp(o) == 0; }
    bool operator!=(const Bound& o) const { return cmp(o) != 0; }

    Bound minWith(const Bound& o) const { return (*this <= o) ? *this : o; }
    Bound maxWith(const Bound& o) const { return (*this >= o) ? *this : o; }

    wide asWide() const {
        if (neg_inf) return -(static_cast<wide>(kI64Max) + 2);
        if (pos_inf) return static_cast<wide>(kI64Max) + 2;
        return static_cast<wide>(v);
    }

    std::string str() const {
        if (neg_inf) return "-inf";
        if (pos_inf) return "+inf";
        return std::to_string(v);
    }
};

inline Bound boundAdd(const Bound& a, const Bound& b) {
    if (a.isNegInf() || b.isNegInf()) return Bound::negInf();
    if (a.isPosInf() || b.isPosInf()) return Bound::posInf();
    return Bound::fromWide(a.asWide() + b.asWide());
}

inline Bound boundSub(const Bound& a, const Bound& b) {
    if (a.isNegInf() || b.isPosInf()) return Bound::negInf();
    if (a.isPosInf() || b.isNegInf()) return Bound::posInf();
    return Bound::fromWide(a.asWide() - b.asWide());
}

inline Bound boundNeg(const Bound& a) {
    if (a.isNegInf()) return Bound::posInf();
    if (a.isPosInf()) return Bound::negInf();
    return Bound::fromWide(-a.asWide());
}

inline bool boundContainsZero(const Bound& lo, const Bound& hi) {
    return lo <= Bound::finite(0) && hi >= Bound::finite(0);
}

// ---------------------------------------------------------------------------
// 3. Interval：闭区间抽象值
// ---------------------------------------------------------------------------

struct Interval {
    Bound lo;
    Bound hi;

    Interval() : lo(Bound::posInf()), hi(Bound::negInf()) {}

    static Interval bottom() { return Interval(); }

    static Interval top() {
        Interval x;
        x.lo = Bound::negInf();
        x.hi = Bound::posInf();
        return x;
    }

    static Interval finite(i64 a, i64 b) {
        Interval x;
        if (a > b) return x;
        x.lo = Bound::finite(a);
        x.hi = Bound::finite(b);
        return x;
    }

    static Interval fromBounds(Bound a, Bound b) {
        Interval x;
        if (a > b) return x;
        x.lo = a;
        x.hi = b;
        return x;
    }

    static Interval singleton(i64 v) { return finite(v, v); }

    static Interval boolean() { return finite(0, 1); }

    bool isBottom() const { return lo > hi; }

    bool isTop() const { return lo.isNegInf() && hi.isPosInf(); }

    bool isSingleton() const {
        return !isBottom() && lo.isFinite() && hi.isFinite() && lo == hi;
    }

    i64 singletonValue() const { return lo.v; }

    bool contains(i64 v) const {
        if (isBottom()) return false;
        return lo <= Bound::finite(v) && hi >= Bound::finite(v);
    }

    bool definitelyPositive() const {
        return !isBottom() && lo > Bound::finite(0);
    }

    bool definitelyNegative() const {
        return !isBottom() && hi < Bound::finite(0);
    }

    bool mayBeZero() const {
        return !isBottom() && lo <= Bound::finite(0) && hi >= Bound::finite(0);
    }

    bool definitelyZero() const { return isSingleton() && lo.v == 0; }

    Interval join(const Interval& o) const {
        if (isBottom()) return o;
        if (o.isBottom()) return *this;
        return fromBounds((lo < o.lo) ? lo : o.lo, (hi > o.hi) ? hi : o.hi);
    }

    Interval meet(const Interval& o) const {
        return fromBounds((lo > o.lo) ? lo : o.lo, (hi < o.hi) ? hi : o.hi);
    }

    bool operator==(const Interval& o) const {
        if (isBottom() && o.isBottom()) return true;
        return lo == o.lo && hi == o.hi;
    }

    bool operator!=(const Interval& o) const { return !(*this == o); }

    // 经典 widening：下界变小直接丢到 -inf，上界变大直接丢到 +inf。
    // 这保证循环分析 terminates，代价是精度可能下降。
    Interval widen(const Interval& old) const {
        if (old.isBottom()) return *this;
        Bound nlo = lo;
        Bound nhi = hi;
        if (lo < old.lo) nlo = Bound::negInf();
        if (hi > old.hi) nhi = Bound::posInf();
        return fromBounds(nlo, nhi);
    }

    // narrowing：只利用新得到的有限信息收紧之前被 widen 放开的端点。
    Interval narrow(const Interval& old) const {
        if (old.isBottom()) return *this;
        Bound nlo = old.lo.isNegInf() ? lo : ((lo > old.lo) ? lo : old.lo);
        Bound nhi = old.hi.isPosInf() ? hi : ((hi < old.hi) ? hi : old.hi);
        return fromBounds(nlo, nhi);
    }

    std::string str() const {
        if (isBottom()) return "bottom";
        return "[" + lo.str() + ", " + hi.str() + "]";
    }
};

// 运算结果：区间 + 是否跨越了 int64 边界（用于溢出诊断）。
struct Arith {
    Interval val;
    bool may_overflow = false;
    bool div_by_zero = false;
    bool bad_shift = false;

    Arith() = default;
    Arith(Interval v) : val(v) {}
};

inline Arith addIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    Arith r;
    r.val.lo = boundAdd(a.lo, b.lo);
    r.val.hi = boundAdd(a.hi, b.hi);
    r.may_overflow = a.lo.isNegInf() == false && a.hi.isPosInf() == false &&
                     b.lo.isNegInf() == false && b.hi.isPosInf() == false &&
                     (!wideFitsI64(a.lo.asWide() + b.lo.asWide()) ||
                      !wideFitsI64(a.hi.asWide() + b.hi.asWide()));
    return r;
}

inline Arith subIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    Arith r;
    r.val.lo = boundSub(a.lo, b.hi);
    r.val.hi = boundSub(a.hi, b.lo);
    r.may_overflow = a.lo.isNegInf() == false && a.hi.isPosInf() == false &&
                     b.lo.isNegInf() == false && b.hi.isPosInf() == false &&
                     (!wideFitsI64(a.lo.asWide() - b.hi.asWide()) ||
                      !wideFitsI64(a.hi.asWide() - b.lo.asWide()));
    return r;
}

inline wide mulWide(wide a, wide b) {
#if defined(__SIZEOF_INT128__)
    // i64 端点相乘最多 126 位，__int128 有符号范围到 127 位，安全。
    return a * b;
#else
    if (a == 0 || b == 0) return 0;
    if (a > 0) {
        if (b > 0 && a > (static_cast<wide>(kI64Max) / b)) return static_cast<wide>(kI64Max) + 2;
        if (b < 0 && b < (static_cast<wide>(kI64Max) / a)) return static_cast<wide>(kI64Min) - 2;
    }
    return a * b;
#endif
}

inline Arith mulIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    if (a.isTop() || b.isTop()) return Arith(Interval::top());
    wide al = a.lo.asWide(), ah = a.hi.asWide();
    wide bl = b.lo.asWide(), bh = b.hi.asWide();
    wide p1 = mulWide(al, bl), p2 = mulWide(al, bh);
    wide p3 = mulWide(ah, bl), p4 = mulWide(ah, bh);
    wide mn = std::min(std::min(p1, p2), std::min(p3, p4));
    wide mx = std::max(std::max(p1, p2), std::max(p3, p4));
    Arith r;
    r.val = Interval::fromBounds(Bound::fromWide(mn), Bound::fromWide(mx));
    r.may_overflow = !wideFitsI64(mn) || !wideFitsI64(mx);
    return r;
}

inline wide divWide(wide a, wide b) {
    if (b == 0) return 0;
#if defined(__SIZEOF_INT128__)
    // 唯一的危险 Corner case：INT128_MIN / -1。我们的端点永远不会是它
    // （i64 端点转换而来），所以这里安全。
    return a / b;
#else
    return a / b;
#endif
}

inline Arith divIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    Arith r;
    if (b.mayBeZero()) {
        r.div_by_zero = true;
        r.val = Interval::top();
        return r;
    }
    if (a.isTop() || b.isTop()) {
        r.val = Interval::top();
        return r;
    }
    wide al = a.lo.asWide(), ah = a.hi.asWide();
    wide bl = b.lo.asWide(), bh = b.hi.asWide();
    wide q1 = divWide(al, bl), q2 = divWide(al, bh);
    wide q3 = divWide(ah, bl), q4 = divWide(ah, bh);
    wide mn = std::min(std::min(q1, q2), std::min(q3, q4));
    wide mx = std::max(std::max(q1, q2), std::max(q3, q4));
    r.val = Interval::fromBounds(Bound::fromWide(mn), Bound::fromWide(mx));
    r.may_overflow = !wideFitsI64(mn) || !wideFitsI64(mx);
    return r;
}

inline Arith modIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    Arith r;
    if (b.mayBeZero()) {
        r.div_by_zero = true;
        r.val = Interval::top();
        return r;
    }
    if (b.isSingleton()) {
        wide d = b.lo.v;
        if (d < 0) d = -d;
        if (d == 1) return Arith(Interval::singleton(0));
        i64 m = static_cast<i64>(d - 1);
        return Arith(Interval::finite(-m, m));
    }
    // 非常数除数：结果绝对值小于除数的最大绝对值；无法收紧时保持 Top。
    return Arith(Interval::top());
}

inline Arith negInterval(const Interval& a) {
    if (a.isBottom()) return Arith(Interval::bottom());
    Arith r;
    r.val = Interval::fromBounds(boundNeg(a.hi), boundNeg(a.lo));
    r.may_overflow = a.lo.isFinite() && a.hi.isFinite() &&
                     (a.lo.v == kI64Min || a.hi.v == kI64Min);
    return r;
}

inline Arith shlIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    Arith r;
    if (!b.lo.isFinite() || !b.hi.isFinite() ||
        b.lo.v < 0 || b.hi.v > 63 || b.lo.v != b.hi.v) {
        r.bad_shift = true;
        r.val = Interval::top();
        return r;
    }
    wide factor = static_cast<wide>(1) << static_cast<int>(b.lo.v);
    Arith m = mulIntervals(a, Interval::fromBounds(Bound::fromWide(factor), Bound::fromWide(factor)));
    r.val = m.val;
    r.may_overflow = m.may_overflow;
    return r;
}

inline Arith shrIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    Arith r;
    if (!b.lo.isFinite() || !b.hi.isFinite() || b.lo.v < 0 || b.hi.v > 63) {
        r.bad_shift = true;
        r.val = Interval::top();
        return r;
    }
    if (a.lo.isNegInf() || a.hi.isPosInf()) {
        r.val = Interval::top();
        return r;
    }
    i64 lo = a.lo.v >> static_cast<int>(b.hi.v);
    i64 hi = a.hi.v >> static_cast<int>(b.lo.v);
    if (lo > hi) std::swap(lo, hi);
    r.val = Interval::finite(lo, hi);
    return r;
}

inline Arith bitAndIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    if (b.isSingleton()) {
        i64 m = b.lo.v;
        if (m >= 0 && a.lo.isFinite() && a.hi.isFinite() && a.lo.v >= 0) {
            return Arith(Interval::finite(0, std::min(a.hi.v, m)));
        }
    }
    if (a.definitelyNegative() || b.definitelyNegative()) return Arith(Interval::top());
    if (!a.lo.isFinite() || !a.hi.isFinite() || !b.lo.isFinite() || !b.hi.isFinite()) {
        return Arith(Interval::top());
    }
    return Arith(Interval::finite(0, std::min(a.hi.v, b.hi.v)));
}

inline Arith bitOrIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    if (a.isSingleton() && b.isSingleton()) {
        return Arith(Interval::singleton(a.lo.v | b.lo.v));
    }
    return Arith(Interval::top());
}

inline Arith bitXorIntervals(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Arith(Interval::bottom());
    if (a.isSingleton() && b.isSingleton()) {
        return Arith(Interval::singleton(a.lo.v ^ b.lo.v));
    }
    return Arith(Interval::top());
}

inline Arith notInterval(const Interval& a) {
    if (a.isBottom()) return Arith(Interval::bottom());
    if (a.isSingleton()) return Arith(Interval::singleton(~a.lo.v));
    return Arith(Interval::top());
}

// 比较运算：返回布尔值域（0 假 / 1 真 / [0,1] 未知）。
inline Interval compareIntervals(const Interval& a, const Interval& b, const std::string& op) {
    if (a.isBottom() || b.isBottom()) return Interval::bottom();
    if (op == "==") {
        if (a.isSingleton() && b.isSingleton())
            return Interval::singleton(a.lo.v == b.lo.v ? 1 : 0);
        if (a.isBottom() || b.isBottom()) return Interval::bottom();
        if (a.hi < b.lo || b.hi < a.lo) return Interval::singleton(0);
        return Interval::boolean();
    }
    if (op == "!=") {
        Interval eq = compareIntervals(a, b, "==");
        if (eq.isSingleton()) return Interval::singleton(eq.lo.v ? 0 : 1);
        return Interval::boolean();
    }
    bool definitely = false;
    bool impossible = false;
    if (op == "<") {
        definitely = a.hi < b.lo;
        impossible = a.lo >= b.hi;
    } else if (op == "<=") {
        definitely = a.hi <= b.lo;
        impossible = a.lo > b.hi;
    } else if (op == ">") {
        definitely = a.lo > b.hi;
        impossible = a.hi <= b.lo;
    } else if (op == ">=") {
        definitely = a.lo >= b.hi;
        impossible = a.hi < b.lo;
    }
    if (definitely) return Interval::singleton(1);
    if (impossible) return Interval::singleton(0);
    return Interval::boolean();
}

inline Interval andBooleans(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Interval::bottom();
    if (a.definitelyZero() || b.definitelyZero()) return Interval::singleton(0);
    if (a.isSingleton() && a.lo.v == 1 && b.isSingleton() && b.lo.v == 1)
        return Interval::singleton(1);
    return Interval::boolean();
}

inline Interval orBooleans(const Interval& a, const Interval& b) {
    if (a.isBottom() || b.isBottom()) return Interval::bottom();
    if ((a.isSingleton() && a.lo.v == 1) || (b.isSingleton() && b.lo.v == 1))
        return Interval::singleton(1);
    if (a.definitelyZero() && b.definitelyZero()) return Interval::singleton(0);
    return Interval::boolean();
}

inline Interval notBoolean(const Interval& a) {
    if (a.isBottom()) return Interval::bottom();
    if (a.isSingleton()) return Interval::singleton(a.lo.v ? 0 : 1);
    return Interval::boolean();
}

// ---------------------------------------------------------------------------
// 4. 表达式词法器与解析器
// ---------------------------------------------------------------------------

enum class TokKind { Ident, Number, Punct, End };

struct Tok {
    TokKind kind = TokKind::End;
    std::string text;
    i64 num = 0;
    int line = 1;
    int col = 1;
};

inline bool exprIdentStart(unsigned char c) {
    return std::isalpha(c) != 0 || c == '_' || c >= 0x80;
}

inline bool exprIdentCont(unsigned char c) {
    return std::isalnum(c) != 0 || c == '_' || c >= 0x80;
}

inline std::vector<Tok> lexExpr(const std::string& s, int line, int colBase) {
    std::vector<Tok> out;
    size_t i = 0;
    int col = colBase;
    const char* two[] = {"<=", ">=", "==", "!=", "&&", "||", "<<", ">>",
                         "+=", "-=", "*=", "/=", "%="};
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == ' ' || c == '\t' || c == '\r') {
            ++i;
            ++col;
            continue;
        }
        Tok t;
        t.line = line;
        t.col = col;
        if (exprIdentStart(c)) {
            size_t st = i;
            while (i < s.size() && exprIdentCont(static_cast<unsigned char>(s[i]))) ++i;
            t.kind = TokKind::Ident;
            t.text = s.substr(st, i - st);
            col += static_cast<int>(i - st);
            out.push_back(t);
            continue;
        }
        if (std::isdigit(c) != 0) {
            size_t st = i;
            int base = 10;
            if (c == '0' && i + 1 < s.size() && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
                base = 16;
                i += 2;
            }
            while (i < s.size()) {
                unsigned char d = static_cast<unsigned char>(s[i]);
                bool ok = (base == 10 && std::isdigit(d)) ||
                          (base == 16 && std::isxdigit(d));
                if (!ok) break;
                ++i;
            }
            t.kind = TokKind::Number;
            t.text = s.substr(st, i - st);
            if (base == 16) {
                unsigned long long v = 0;
                for (size_t k = base == 16 ? 2 : 0; k < t.text.size(); ++k) {
                    v = v * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(t.text[k]))
                        ? t.text[k] - '0'
                        : (std::tolower(static_cast<unsigned char>(t.text[k])) - 'a' + 10));
                }
                t.num = static_cast<i64>(v);
            } else {
                unsigned long long v = 0;
                bool ovf = false;
                for (char ch : t.text) {
                    unsigned d = static_cast<unsigned>(ch - '0');
                    if (v > (static_cast<unsigned long long>(kI64Max) - d) / 10) {
                        v = static_cast<unsigned long long>(kI64Max);
                        ovf = true;
                        break;
                    }
                    v = v * 10 + d;
                }
                t.num = ovf ? kI64Max : static_cast<i64>(v);
            }
            col += static_cast<int>(i - st);
            out.push_back(t);
            continue;
        }
        bool matched = false;
        if (i + 1 < s.size()) {
            std::string pair = s.substr(i, 2);
            for (const char* p : two) {
                if (pair == p) {
                    t.kind = TokKind::Punct;
                    t.text = pair;
                    out.push_back(t);
                    i += 2;
                    col += 2;
                    matched = true;
                    break;
                }
            }
        }
        if (matched) continue;
        t.kind = TokKind::Punct;
        t.text = std::string(1, static_cast<char>(c));
        out.push_back(t);
        ++i;
        ++col;
    }
    Tok e;
    e.kind = TokKind::End;
    e.line = line;
    e.col = col;
    out.push_back(e);
    return out;
}

struct Expr {
    enum class Kind { Lit, Var, Unary, Binary, Ternary };
    Kind kind = Kind::Lit;
    std::string op;
    i64 lit = 0;
    std::string name;
    std::unique_ptr<Expr> a;
    std::unique_ptr<Expr> b;
    std::unique_ptr<Expr> c;
    int line = 1;
    int col = 1;

    static std::unique_ptr<Expr> make(Kind k, const std::string& op, int line, int col) {
        auto e = std::unique_ptr<Expr>(new Expr());
        e->kind = k;
        e->op = op;
        e->line = line;
        e->col = col;
        return e;
    }
};

inline int precedenceOf(const std::string& op) {
    if (op == "||") return 1;
    // 赋值运算符在分析中只是"副作用载体"，最低优先级即可。
    if (op == "=" || op == "+=" || op == "-=" || op == "*=" ||
        op == "/=" || op == "%=") return 1;
    if (op == "&&") return 2;
    if (op == "|") return 3;
    if (op == "^") return 4;
    if (op == "&") return 5;
    if (op == "==" || op == "!=") return 6;
    if (op == "<" || op == "<=" || op == ">" || op == ">=") return 7;
    if (op == "<<" || op == ">>") return 8;
    if (op == "+" || op == "-") return 9;
    if (op == "*" || op == "/" || op == "%") return 10;
    return 0;
}

class ExprParser {
public:
    explicit ExprParser(std::vector<Tok> toks) : t_(std::move(toks)) {}

    std::unique_ptr<Expr> parseAll() {
        auto e = parseBinary(1);
        if (peek().kind != TokKind::End && !failed_) {
            // 忽略无法解析的尾巴，交给上层逐行分析器保守处理。
            failed_ = true;
        }
        return e;
    }

    bool failed() const { return failed_; }

private:
    std::vector<Tok> t_;
    size_t p_ = 0;
    bool failed_ = false;

    const Tok& peek() const { return t_[p_ < t_.size() ? p_ : t_.size() - 1]; }

    bool accept(const std::string& s) {
        if (peek().text == s && peek().kind != TokKind::End) {
            ++p_;
            return true;
        }
        return false;
    }

    std::unique_ptr<Expr> parseBinary(int minPrec) {
        auto lhs = parseUnary();
        while (!failed_) {
            const Tok& tk = peek();
            if (tk.kind != TokKind::Punct) break;
            int prec = precedenceOf(tk.text);
            if (prec < minPrec || prec == 0) break;
            std::string op = tk.text;
            int line = tk.line, col = tk.col;
            ++p_;
            auto rhs = parseBinary(prec + 1);
            auto node = Expr::make(Expr::Kind::Binary, op, line, col);
            node->a = std::move(lhs);
            node->b = std::move(rhs);
            lhs = std::move(node);
        }
        if (!failed_ && minPrec == 1 && peek().text == "?") {
            ++p_;
            auto yes = parseBinary(1);
            if (accept(":")) {
                auto no = parseBinary(1);
                auto node = Expr::make(Expr::Kind::Ternary, "?:", lhs->line, lhs->col);
                node->a = std::move(lhs);
                node->b = std::move(yes);
                node->c = std::move(no);
                lhs = std::move(node);
            } else {
                failed_ = true;
            }
        }
        return lhs;
    }

    std::unique_ptr<Expr> parseUnary() {
        const Tok tk = peek();
        if (tk.kind == TokKind::Punct &&
            (tk.text == "+" || tk.text == "-" || tk.text == "!" || tk.text == "~")) {
            ++p_;
            auto sub = parseUnary();
            auto node = Expr::make(Expr::Kind::Unary, tk.text, tk.line, tk.col);
            node->a = std::move(sub);
            return node;
        }
        return parsePrimary();
    }

    std::unique_ptr<Expr> parsePrimary() {
        Tok tk = peek();
        if (tk.kind == TokKind::Number) {
            ++p_;
            auto e = Expr::make(Expr::Kind::Lit, tk.text, tk.line, tk.col);
            e->lit = tk.num;
            return e;
        }
        if (tk.kind == TokKind::Ident) {
            ++p_;
            auto e = Expr::make(Expr::Kind::Var, tk.text, tk.line, tk.col);
            e->name = tk.text;
            return e;
        }
        if (accept("(")) {
            auto e = parseBinary(1);
            if (!accept(")")) failed_ = true;
            return e;
        }
        failed_ = true;
        auto e = Expr::make(Expr::Kind::Lit, "0", tk.line, tk.col);
        return e;
    }
};

inline std::unique_ptr<Expr> parseExprText(const std::string& text, int line, int col,
                                            bool* ok = nullptr) {
    ExprParser p(lexExpr(text, line, col));
    auto e = p.parseAll();
    if (ok) *ok = !p.failed();
    return e;
}

// ---------------------------------------------------------------------------
// 5. 语句 AST 与源码结构化
// ---------------------------------------------------------------------------

struct Stmt {
    enum class Kind { Block, Assign, Assume, Assert, If, While, For, Eval, Skip };
    Kind kind = Kind::Skip;
    std::vector<std::unique_ptr<Stmt>> body;
    std::vector<std::unique_ptr<Stmt>> alt;
    std::unique_ptr<Expr> cond;
    std::unique_ptr<Expr> expr;
    std::unique_ptr<Expr> init;
    std::unique_ptr<Expr> step;
    std::string name;
    int line = 1;
    int col = 1;
    std::string raw;

    static std::unique_ptr<Stmt> make(Kind k, int line, int col) {
        auto s = std::unique_ptr<Stmt>(new Stmt());
        s->kind = k;
        s->line = line;
        s->col = col;
        return s;
    }
};

inline std::vector<std::string> splitLines(const std::string& src) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : src) {
        if (c == '\r') continue;
        if (c == '\n') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

inline bool startsWithWord(const std::string& s, const char* word) {
    size_t n = std::strlen(word);
    if (s.size() < n) return false;
    if (s.compare(0, n, word) != 0) return false;
    if (s.size() == n) return true;
    unsigned char c = static_cast<unsigned char>(s[n]);
    return !std::isalnum(c) && c != '_';
}

inline std::string stripComment(const std::string& s, bool& in_block) {
    std::string out;
    bool in_str = false;
    char quote = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (in_block) {
            if (c == '*' && i + 1 < s.size() && s[i + 1] == '/') {
                in_block = false;
                ++i;
            }
            continue;
        }
        if (in_str) {
            out += c;
            if (c == '\\' && i + 1 < s.size()) {
                out += s[++i];
                continue;
            }
            if (c == quote) in_str = false;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_str = true;
            quote = c;
            out += c;
            continue;
        }
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') break;
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            in_block = true;
            ++i;
            continue;
        }
        if (c == '#') break;
        out += c;
    }
    return out;
}

inline size_t findMatchingParen(const std::string& s, size_t open, char openCh, char closeCh) {
    int depth = 0;
    bool in_str = false;
    char quote = 0;
    for (size_t i = open; i < s.size(); ++i) {
        char c = s[i];
        if (in_str) {
            if (c == '\\') {
                ++i;
                continue;
            }
            if (c == quote) in_str = false;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_str = true;
            quote = c;
            continue;
        }
        if (c == openCh) ++depth;
        if (c == closeCh) {
            --depth;
            if (depth == 0) return i;
        }
    }
    return std::string::npos;
}

inline size_t findTopLevelAssign(const std::string& s) {
    int depth = 0;
    bool in_str = false;
    char quote = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (in_str) {
            if (c == '\\') {
                ++i;
                continue;
            }
            if (c == quote) in_str = false;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_str = true;
            quote = c;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') ++depth;
        if (c == ')' || c == ']' || c == '}') --depth;
        if (depth != 0) continue;
        if (c == '=') {
            if (i + 1 < s.size() && s[i + 1] == '=') { ++i; continue; }
            if (i > 0 && (s[i - 1] == '<' || s[i - 1] == '>' || s[i - 1] == '!' ||
                          s[i - 1] == '+' || s[i - 1] == '-' || s[i - 1] == '*' ||
                          s[i - 1] == '/' || s[i - 1] == '%' || s[i - 1] == '&' ||
                          s[i - 1] == '|' || s[i - 1] == '^')) continue;
            return i;
        }
    }
    return std::string::npos;
}

// 找出顶层的复合赋值位置（+= -= *= /= %=）。findTopLevelAssign 会刻意跳过
// 这些位置，因为 '=' 的前一个字符是运算符；复合赋值必须在调用它之前单独识别。
inline std::pair<size_t, std::string> findTopLevelCompound(const std::string& s) {
    int depth = 0;
    bool in_str = false;
    char quote = 0;
    for (size_t i = 0; i + 1 < s.size(); ++i) {
        char c = s[i];
        if (in_str) {
            if (c == '\\') { ++i; continue; }
            if (c == quote) in_str = false;
            continue;
        }
        if (c == '"' || c == '\'') { in_str = true; quote = c; continue; }
        if (c == '(' || c == '[' || c == '{') { ++depth; continue; }
        if (c == ')' || c == ']' || c == '}') { --depth; continue; }
        if (depth != 0) continue;
        std::string op = s.substr(i, 2);
        if (op == "+=" || op == "-=" || op == "*=" || op == "/=" || op == "%=") {
            return std::make_pair(i, op);
        }
    }
    return std::make_pair(std::string::npos, std::string());
}

inline std::string lastIdentifier(const std::string& s) {
    std::string best;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (exprIdentStart(c)) {
            size_t st = i;
            while (i < s.size() && exprIdentCont(static_cast<unsigned char>(s[i]))) ++i;
            best = s.substr(st, i - st);
        } else {
            ++i;
        }
    }
    return best;
}

inline std::string stripDeclPrefix(std::string s) {
    bool changed = true;
    while (changed) {
        changed = false;
        s = trimCopy(s);
        const char* prefixes[] = {
            "创建", "定义", "局部", "整数", "长整数", "变量", "常量", "假设",
            "int ", "i64 ", "long ", "long long ", "var ", "let ", "const ",
            "integer ", "num ", "auto ", "signed ", "unsigned "
        };
        for (const char* p : prefixes) {
            size_t n = std::strlen(p);
            if (s.size() >= n && s.compare(0, n, p) == 0) {
                s = s.substr(n);
                changed = true;
                break;
            }
        }
    }
    return trimCopy(s);
}

class SourceParser {
public:
    explicit SourceParser(const std::vector<std::string>& lines) : lines_(lines) {}

    std::vector<std::unique_ptr<Stmt>> parseAll() {
        size_t i = 0;
        return parseBlock(i);
    }

private:
    const std::vector<std::string>& lines_;

    std::string code(size_t idx) const {
        if (idx >= lines_.size()) return std::string();
        bool block = false;
        return trimCopy(stripComment(lines_[idx], block));
    }

    static bool isCloseLine(const std::string& s) {
        return !s.empty() && s[0] == '}';
    }

    static std::string afterClose(const std::string& s) {
        size_t i = 0;
        while (i < s.size() && s[i] == '}') ++i;
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        return s.substr(i);
    }

    std::vector<std::unique_ptr<Stmt>> parseBlock(size_t& i) {
        std::vector<std::unique_ptr<Stmt>> out;
        while (i < lines_.size()) {
            std::string s = code(i);
            if (s.empty()) { ++i; continue; }
            if (isCloseLine(s)) break;
            std::string low = lowerCopy(s);
            if (startsWithWord(s, "if") || s.rfind("如果", 0) == 0) {
                auto st = parseIf(i, s);
                if (st) out.push_back(std::move(st));
                continue;
            }
            if (startsWithWord(s, "while") || s.rfind("当", 0) == 0) {
                auto st = parseWhile(i, s);
                if (st) out.push_back(std::move(st));
                continue;
            }
            if (startsWithWord(s, "for") || s.rfind("循环", 0) == 0) {
                auto st = parseFor(i, s);
                if (st) out.push_back(std::move(st));
                continue;
            }
            auto st = parseSimple(i, s);
            if (st) out.push_back(std::move(st));
            ++i;
            (void)low;
        }
        return out;
    }

    static std::string parenBody(const std::string& s, size_t& open) {
        open = std::string::npos;
        size_t l = s.find('(');
        if (l == std::string::npos) l = s.find('（');
        char oc = l == std::string::npos ? '(' : s[l];
        char cc = oc == '（' ? '）' : ')';
        if (l == std::string::npos) return std::string();
        size_t r = findMatchingParen(s, l, oc, cc);
        if (r == std::string::npos) return std::string();
        open = l;
        return s.substr(l + 1, r - l - 1);
    }

    bool consumeOpenBrace(std::string s, size_t open) {
        if (open == std::string::npos) return false;
        size_t k = s.find('{', open);
        if (k != std::string::npos && k + 1 < s.size() && !trimCopy(s.substr(k + 1)).empty()) {
            return true; // 同一行还有语句体，作为独立语句解析
        }
        return true; // 花括号在同一行即可，是否另起一行由 parseBlock 的 } 检测处理
    }

    std::unique_ptr<Stmt> parseIf(size_t& i, const std::string& original) {
        size_t open = std::string::npos;
        std::string body = parenBody(original, open);
        if (open == std::string::npos) return nullptr;
        bool ok = false;
        auto cond = parseExprText(body, static_cast<int>(i) + 1, static_cast<int>(open) + 2, &ok);
        if (!ok) return nullptr;
        auto node = Stmt::make(Stmt::Kind::If, static_cast<int>(i) + 1, 1);
        node->cond = std::move(cond);
        node->raw = original;
        ++i;
        node->body = parseBlock(i);
        if (i < lines_.size()) {
            std::string close = afterClose(code(i));
            if (!close.empty()) {
                std::string low = lowerCopy(close);
                if (startsWithWord(close, "else")) {
                    std::string rest = trimCopy(close.substr(4));
                    if (startsWithWord(rest, "if") || rest.rfind("如果", 0) == 0) {
                        // else if：直接复用递归，但当前 } 已被读到，不推进 i。
                        auto nested = parseIfFromLine(i, rest);
                        if (nested) {
                            node->alt.push_back(std::move(nested));
                        }
                    } else {
                        ++i;
                        node->alt = parseBlock(i);
                    }
                    if (i < lines_.size() && isCloseLine(code(i))) ++i;
                } else {
                    ++i;
                }
            } else {
                ++i;
            }
        }
        return node;
    }

    std::unique_ptr<Stmt> parseIfFromLine(size_t& i, const std::string& rest) {
        size_t open = std::string::npos;
        std::string body = parenBody(rest, open);
        if (open == std::string::npos) return nullptr;
        bool ok = false;
        auto cond = parseExprText(body, static_cast<int>(i) + 1, 1, &ok);
        if (!ok) return nullptr;
        auto node = Stmt::make(Stmt::Kind::If, static_cast<int>(i) + 1, 1);
        node->cond = std::move(cond);
        node->raw = rest;
        ++i;
        node->body = parseBlock(i);
        return node;
    }

    std::unique_ptr<Stmt> parseWhile(size_t& i, const std::string& original) {
        size_t open = std::string::npos;
        std::string body = parenBody(original, open);
        if (open == std::string::npos) return nullptr;
        bool ok = false;
        auto cond = parseExprText(body, static_cast<int>(i) + 1, static_cast<int>(open) + 2, &ok);
        if (!ok) return nullptr;
        auto node = Stmt::make(Stmt::Kind::While, static_cast<int>(i) + 1, 1);
        node->cond = std::move(cond);
        node->raw = original;
        ++i;
        node->body = parseBlock(i);
        if (i < lines_.size() && isCloseLine(code(i))) ++i;
        return node;
    }

    std::unique_ptr<Stmt> parseFor(size_t& i, const std::string& original) {
        size_t open = std::string::npos;
        std::string body = parenBody(original, open);
        if (open == std::string::npos) return nullptr;
        std::vector<std::string> parts;
        size_t start = 0;
        int depth = 0;
        for (size_t k = 0; k <= body.size(); ++k) {
            if (k == body.size() || (body[k] == ';' && depth == 0)) {
                parts.push_back(body.substr(start, k - start));
                start = k + 1;
                continue;
            }
            if (body[k] == '(') ++depth;
            if (body[k] == ')') --depth;
        }
        if (parts.size() < 3) return nullptr;
        auto node = Stmt::make(Stmt::Kind::For, static_cast<int>(i) + 1, 1);
        bool ok1 = false, ok2 = false, ok3 = false;
        node->init = parseExprText(parts[0], static_cast<int>(i) + 1, 1, &ok1);
        node->cond = parseExprText(parts[1], static_cast<int>(i) + 1, 1, &ok2);
        node->step = parseExprText(parts[2], static_cast<int>(i) + 1, 1, &ok3);
        if (!ok1 || !ok2 || !ok3) return nullptr;
        node->raw = original;
        ++i;
        node->body = parseBlock(i);
        if (i < lines_.size() && isCloseLine(code(i))) ++i;
        return node;
    }

    std::unique_ptr<Stmt> parseSimple(size_t idx, const std::string& original) {
        std::string s = trimCopy(original);
        if (s.empty()) return nullptr;
        int line = static_cast<int>(idx) + 1;
        // 去掉行尾的花括号，例如 "x = 1; }"
        if (!s.empty() && s.back() == '}') s = trimCopy(s.substr(0, s.size() - 1));
        if (s.empty()) return nullptr;

        size_t keywordLen = 0;
        Stmt::Kind kind = Stmt::Kind::Eval;
        if (startsWithWord(s, "assume") || s.rfind("假设", 0) == 0) {
            kind = Stmt::Kind::Assume;
            keywordLen = startsWithWord(s, "assume") ? 6 : 2;
        } else if (startsWithWord(s, "assert") || s.rfind("断言", 0) == 0) {
            kind = Stmt::Kind::Assert;
            keywordLen = startsWithWord(s, "assert") ? 6 : 2;
        }
        if (keywordLen != 0) {
            std::string rest = trimCopy(s.substr(keywordLen));
            size_t open = std::string::npos;
            std::string body = parenBody(rest, open);
            if (open == std::string::npos) body = rest;
            bool ok = false;
            auto e = parseExprText(body, line, 1, &ok);
            if (!ok) return nullptr;
            auto node = Stmt::make(kind, line, 1);
            node->expr = std::move(e);
            node->raw = original;
            return node;
        }

        if (startsWithWord(s, "return") || s.rfind("返回", 0) == 0) {
            size_t pos = startsWithWord(s, "return") ? 6 : 2;
            std::string rest = trimCopy(s.substr(pos));
            if (rest.empty()) return nullptr;
            bool ok = false;
            auto e = parseExprText(rest, line, 1, &ok);
            if (!ok) return nullptr;
            auto node = Stmt::make(Stmt::Kind::Eval, line, 1);
            node->expr = std::move(e);
            node->raw = original;
            return node;
        }

        std::string work = stripDeclPrefix(s);
        std::pair<size_t, std::string> comp = findTopLevelCompound(work);
        if (comp.first != std::string::npos) {
            std::string lhs = trimCopy(work.substr(0, comp.first));
            std::string rhs = trimCopy(work.substr(comp.first + 2));
            while (!rhs.empty() && rhs.back() == ';') rhs = trimCopy(rhs.substr(0, rhs.size() - 1));
            std::string name = lastIdentifier(lhs);
            if (name.empty()) return nullptr;
            bool ok = false;
            auto e = parseExprText(name + " " + comp.second + " (" + rhs + ")", line, 1, &ok);
            if (!ok) return nullptr;
            auto node = Stmt::make(Stmt::Kind::Assign, line, 1);
            node->name = name;
            node->expr = std::move(e);
            node->raw = original;
            return node;
        }
        size_t eq = findTopLevelAssign(work);
        if (eq == std::string::npos) {
            // x++ / x--
            for (const char* suf : {"++", "--"}) {
                size_t n = std::strlen(suf);
                if (work.size() > n && work.compare(work.size() - n, n, suf) == 0) {
                    std::string name = lastIdentifier(work.substr(0, work.size() - n));
                    if (name.empty()) return nullptr;
                    auto node = Stmt::make(Stmt::Kind::Assign, line, 1);
                    node->name = name;
                    node->expr = parseExprText(name + (std::string(suf) == "++" ? " + 1" : " - 1"),
                                                line, 1, nullptr);
                    node->raw = original;
                    return node;
                }
            }
            return nullptr;
        }

        std::string lhs = trimCopy(work.substr(0, eq));
        std::string rhs = trimCopy(work.substr(eq + 1));
        while (!rhs.empty() && rhs.back() == ';') rhs = trimCopy(rhs.substr(0, rhs.size() - 1));
        std::string name = lastIdentifier(lhs);
        if (name.empty()) return nullptr;
        if (lhs.find('[') != std::string::npos) return nullptr; // 数组元素不在此层分析

        bool compound = false;
        std::string op;
        for (const char* c : {"+", "-", "*", "/", "%"}) {
            if (!lhs.empty() && lhs.back() == c[0]) {
                compound = true;
                op = c;
                break;
            }
        }
        std::string exprText = compound ? (name + " " + op + " (" + rhs + ")") : rhs;
        bool ok = false;
        auto e = parseExprText(exprText, line, 1, &ok);
        if (!ok) return nullptr;
        auto node = Stmt::make(Stmt::Kind::Assign, line, 1);
        node->name = name;
        node->expr = std::move(e);
        node->raw = original;
        return node;
    }
};

// ---------------------------------------------------------------------------
// 6. 抽象状态、条件细化与语句执行
// ---------------------------------------------------------------------------

struct State {
    bool reachable = true;
    std::map<std::string, Interval> vars;
    std::set<std::string> uninit;

    Interval get(const std::string& name) const {
        auto it = vars.find(name);
        if (it != vars.end()) return it->second;
        return Interval::top();
    }

    void set(const std::string& name, const Interval& v) { vars[name] = v; }
};

inline State joinStates(const State& a, const State& b) {
    if (!a.reachable) return b;
    if (!b.reachable) return a;
    State r;
    for (const auto& kv : a.vars) {
        auto it = b.vars.find(kv.first);
        r.vars[kv.first] = (it == b.vars.end()) ? Interval::top() : kv.second.join(it->second);
    }
    for (const auto& kv : b.vars) {
        if (r.vars.find(kv.first) == r.vars.end()) r.vars[kv.first] = Interval::top();
    }
    for (const std::string& n : a.uninit) {
        if (b.uninit.count(n)) r.uninit.insert(n);
    }
    return r;
}

inline State widenStates(const State& old, const State& now) {
    if (!old.reachable) return now;
    if (!now.reachable) return old;
    State r;
    for (const auto& kv : now.vars) {
        auto it = old.vars.find(kv.first);
        r.vars[kv.first] = (it == old.vars.end()) ? kv.second : kv.second.widen(it->second);
    }
    r.uninit = now.uninit;
    return r;
}

inline State narrowStates(const State& old, const State& now) {
    if (!old.reachable) return now;
    if (!now.reachable) return old;
    State r;
    for (const auto& kv : now.vars) {
        auto it = old.vars.find(kv.first);
        r.vars[kv.first] = (it == old.vars.end()) ? kv.second : kv.second.narrow(it->second);
    }
    r.uninit = now.uninit;
    return r;
}

inline bool statesEqual(const State& a, const State& b) {
    if (a.reachable != b.reachable) return false;
    if (a.vars.size() != b.vars.size()) return false;
    if (a.uninit != b.uninit) return false;
    for (const auto& kv : a.vars) {
        auto it = b.vars.find(kv.first);
        if (it == b.vars.end() || !(it->second == kv.second)) return false;
    }
    return true;
}

// 报告上下文：发现、统计与选项快照。
struct Ctx {
    struct Finding {
        std::string rule;
        std::string severity;
        int line = 1;
        int col = 1;
        std::string message;
        std::string evidence;
        std::string suggestion;
        std::string source;
    };

    std::vector<Finding> findings;
    std::vector<std::string> lines;
    std::set<std::string> disabled;
    std::string severity_floor = "note";
    int widen_limit = 8;
    int narrow_limit = 4;
    int proved_safe = 0;
    int unknown_results = 0;
    int statements = 0;
    int loops = 0;
    int iterations = 0;
    bool stop_after_first = false;

    static int severityRank(const std::string& s) {
        if (s == "error") return 3;
        if (s == "warning") return 2;
        return 1;
    }

    void add(const std::string& rule, int line, int col, const std::string& message,
             const std::string& evidence, const std::string& suggestion,
             const std::string& source = std::string()) {
        if (disabled.count(rule)) return;
        const Rule* r = findRule(rule);
        std::string sev = r ? r->severity : "note";
        if (severityRank(sev) < severityRank(severity_floor)) return;
        for (const Finding& f : findings) {
            if (f.rule == rule && f.line == line && f.col == col && f.message == message) return;
        }
        Finding f;
        f.rule = rule;
        f.severity = sev;
        f.line = line;
        f.col = col;
        f.message = message;
        f.evidence = evidence;
        f.suggestion = suggestion;
        f.source = source;
        if (line >= 1 && line <= static_cast<int>(lines.size())) f.source = lines[line - 1];
        findings.push_back(f);
    }

    std::string sourceAt(int line) const {
        if (line < 1 || line > static_cast<int>(lines.size())) return std::string();
        return lines[line - 1];
    }
};

struct EvalResult {
    Interval val;
    bool ok = true;
};

class Interpreter {
public:
    explicit Interpreter(Ctx& ctx) : ctx_(ctx) {}

    void run(const std::vector<std::unique_ptr<Stmt>>& body, State& st) {
        for (const auto& s : body) exec(*s, st);
    }

private:
    Ctx& ctx_;

    void noteArithmetic(const Arith& a, int line, int col, const std::string& source) {
        if (a.div_by_zero) {
            ctx_.add("R2002", line, col,
                     "除式的分母可能为零",
                     "分母区间包含 0；该表达式在某些输入下会触发除零异常。",
                     "在除法之前证明分母非零。", source);
        }
        if (a.bad_shift) {
            ctx_.add("R2006", line, col,
                     "移位计数可能超出 [0,63]",
                     "移位计数的区间不是唯一的合法常量。",
                     "把移位计数写成 0..63 的常量或用 assume 限定。", source);
        }
        if (a.may_overflow) {
            ctx_.add("R2001", line, col,
                     "整数运算可能溢出",
                     "运算区间的端点超出 int64 可表示范围：" + a.val.str() + "。",
                     "收紧输入区间，或改用 bigint。", source);
            return;
        }
        ++ctx_.proved_safe;
    }

    void noteUninit(const std::string& name, int line, int col, const State& st,
                    const std::string& source) {
        if (st.uninit.count(name)) {
            ctx_.add("R2007", line, col,
                     "读取未初始化的整数变量 '" + name + "'",
                     "该变量尚未被赋值，当前值不确定。",
                     "在使用前显式赋初值。", source);
        }
    }

    EvalResult eval(const Expr& e, State& st) {
        switch (e.kind) {
            case Expr::Kind::Lit:
                return EvalResult{Interval::singleton(e.lit), true};
            case Expr::Kind::Var: {
                noteUninit(e.name, e.line, e.col, st, ctx_.sourceAt(e.line));
                return EvalResult{st.get(e.name), true};
            }
            case Expr::Kind::Unary: {
                EvalResult a = eval(*e.a, st);
                if (e.op == "-") {
                    Arith r = negInterval(a.val);
                    noteArithmetic(r, e.line, e.col, ctx_.sourceAt(e.line));
                    return EvalResult{r.val, true};
                }
                if (e.op == "~") {
                    Arith r = notInterval(a.val);
                    noteArithmetic(r, e.line, e.col, ctx_.sourceAt(e.line));
                    return EvalResult{r.val, true};
                }
                if (e.op == "!") {
                    return EvalResult{notBoolean(a.val), true};
                }
                return EvalResult{a.val, true};
            }
            case Expr::Kind::Binary: {
                if (e.op == "&&" || e.op == "||") {
                    EvalResult a = eval(*e.a, st);
                    EvalResult b = eval(*e.b, st);
                    Interval r = (e.op == "&&") ? andBooleans(a.val, b.val)
                                                : orBooleans(a.val, b.val);
                    return EvalResult{r, true};
                }
                EvalResult a = eval(*e.a, st);
                EvalResult b = eval(*e.b, st);
                Arith r;
                if (e.op == "=" || e.op == "+=" || e.op == "-=" ||
                    e.op == "*=" || e.op == "/=" || e.op == "%=") {
                    // 复合赋值在表达式求值层只返回右值区间；实际写回由
                    // execEvalOnly / Assign 语句负责，避免重复诊断。
                    if (e.op == "=") return EvalResult{b.val, true};
                    if (e.op == "+=") r = addIntervals(a.val, b.val);
                    else if (e.op == "-=") r = subIntervals(a.val, b.val);
                    else if (e.op == "*=") r = mulIntervals(a.val, b.val);
                    else if (e.op == "/=") r = divIntervals(a.val, b.val);
                    else r = modIntervals(a.val, b.val);
                    noteArithmetic(r, e.line, e.col, ctx_.sourceAt(e.line));
                    return EvalResult{r.val, true};
                }
                if (e.op == "+") r = addIntervals(a.val, b.val);
                else if (e.op == "-") r = subIntervals(a.val, b.val);
                else if (e.op == "*") r = mulIntervals(a.val, b.val);
                else if (e.op == "/") r = divIntervals(a.val, b.val);
                else if (e.op == "%") r = modIntervals(a.val, b.val);
                else if (e.op == "<<") r = shlIntervals(a.val, b.val);
                else if (e.op == ">>") r = shrIntervals(a.val, b.val);
                else if (e.op == "&") r = bitAndIntervals(a.val, b.val);
                else if (e.op == "|") r = bitOrIntervals(a.val, b.val);
                else if (e.op == "^") r = bitXorIntervals(a.val, b.val);
                else {
                    return EvalResult{compareIntervals(a.val, b.val, e.op), true};
                }
                noteArithmetic(r, e.line, e.col, ctx_.sourceAt(e.line));
                if (r.val.isTop() && !r.may_overflow && !r.div_by_zero && !r.bad_shift)
                    ++ctx_.unknown_results;
                return EvalResult{r.val, true};
            }
            case Expr::Kind::Ternary: {
                EvalResult c = eval(*e.a, st);
                if (c.val.isSingleton()) {
                    return c.val.lo.v ? eval(*e.b, st) : eval(*e.c, st);
                }
                EvalResult x = eval(*e.b, st);
                EvalResult y = eval(*e.c, st);
                return EvalResult{x.val.join(y.val), true};
            }
        }
        return EvalResult{Interval::top(), false};
    }

    // 根据条件把状态收紧。truth=true 表示条件成立分支。
    void refine(const Expr& e, State& st, bool truth) {
        if (!st.reachable) return;
        if (e.kind == Expr::Kind::Unary && e.op == "!") {
            refine(*e.a, st, !truth);
            return;
        }
        if (e.kind == Expr::Kind::Unary && e.op == "+" && e.a->kind == Expr::Kind::Var &&
            truth) {
            // +x 等价于 x，除了未初始化说明不变。
            return;
        }
        if (e.kind == Expr::Kind::Binary && (e.op == "&&" || e.op == "||")) {
            if ((e.op == "&&" && truth) || (e.op == "||" && !truth)) {
                refine(*e.a, st, truth);
                refine(*e.b, st, truth);
            }
            return;
        }
        if (e.kind == Expr::Kind::Var) {
            State probe = st;
            Interval cur = probe.get(e.name);
            Interval want = truth ? Interval::singleton(1) : Interval::singleton(0);
            Interval next = cur.meet(want);
            if (next.isBottom()) return;
            st.set(e.name, next);
            return;
        }
        if (e.kind != Expr::Kind::Binary) return;
        const Expr* lhs = e.a.get();
        const Expr* rhs = e.b.get();
        std::string op = e.op;
        if (rhs->kind != Expr::Kind::Var && lhs->kind == Expr::Kind::Var) {
            // 标准形式：变量在左。
        } else if (lhs->kind != Expr::Kind::Var && rhs->kind == Expr::Kind::Var) {
            std::swap(lhs, rhs);
            if (op == "<") op = ">";
            else if (op == "<=") op = ">=";
            else if (op == ">") op = "<";
            else if (op == ">=") op = "<=";
        } else {
            return;
        }
        const std::string& name = lhs->name;
        State probe = st;
        EvalResult rv = eval(*rhs, probe);
        if (!rv.ok || rv.val.isBottom() || rv.val.isTop()) return;
        Interval cur = st.get(name);
        Interval next = cur;
        if (!truth) {
            if (op == "==") return;
            if (op == "!=") {
                rv.val = Interval::singleton(rv.val.lo.v);
                next = cur.meet(rv.val);
                st.set(name, next);
                return;
            }
            if (op == "<") op = ">=";
            else if (op == "<=") op = ">";
            else if (op == ">") op = "<=";
            else if (op == ">=") op = "<";
        }
        if (op == "==") {
            next = cur.meet(rv.val);
        } else if (op == "!=") {
            // 只在常数单点时有意义，区间无法从 != 中收益。
            return;
        } else if (op == "<") {
            if (rv.val.hi.isFinite() && rv.val.hi.v == kI64Min) return;
            if (rv.val.hi.isFinite()) next = cur.meet(Interval::fromBounds(cur.lo, Bound::finite(rv.val.hi.v - 1)));
        } else if (op == "<=") {
            if (rv.val.hi.isFinite()) next = cur.meet(Interval::fromBounds(cur.lo, rv.val.hi));
        } else if (op == ">") {
            if (rv.val.lo.isFinite() && rv.val.lo.v == kI64Max) return;
            if (rv.val.lo.isFinite()) next = cur.meet(Interval::fromBounds(Bound::finite(rv.val.lo.v + 1), cur.hi));
        } else if (op == ">=") {
            if (rv.val.lo.isFinite()) next = cur.meet(Interval::fromBounds(rv.val.lo, cur.hi));
        }
        if (next.isBottom()) return;
        st.set(name, next);
    }

    void exec(const Stmt& s, State& st) {
        if (!st.reachable) return;
        ++ctx_.statements;
        switch (s.kind) {
            case Stmt::Kind::Block:
                for (const auto& c : s.body) exec(*c, st);
                return;
            case Stmt::Kind::Skip:
                return;
            case Stmt::Kind::Assign: {
                EvalResult r = eval(*s.expr, st);
                st.set(s.name, r.val);
                st.uninit.erase(s.name);
                return;
            }
            case Stmt::Kind::Assume: {
                EvalResult r = eval(*s.expr, st);
                Interval cond = r.val;
                if (cond.definitelyZero()) {
                    ctx_.add("R2009", s.line, s.col,
                             "假设与已知事实矛盾",
                             "条件区间恒为 0，后续状态不可达。",
                             "检查 assume 的符号或更早的赋值。", s.raw);
                    st.reachable = false;
                } else {
                    refine(*s.expr, st, true);
                }
                return;
            }
            case Stmt::Kind::Assert: {
                EvalResult r = eval(*s.expr, st);
                if (r.val.definitelyZero()) {
                    ctx_.add("R2008", s.line, s.col,
                             "断言必然失败",
                             "条件区间恒为 0。",
                             "修正断言或前置条件。", s.raw);
                    st.reachable = false;
                } else if (!r.val.isSingleton() || r.val.lo.v != 1) {
                    ctx_.add("R2003", s.line, s.col,
                             "断言无法证明",
                             "条件区间为 " + r.val.str() + "，证据不足。",
                             "补充 assume 或更具体的不等式。", s.raw);
                }
                return;
            }
            case Stmt::Kind::Eval: {
                eval(*s.expr, st);
                return;
            }
            case Stmt::Kind::If: {
                State yes = st;
                State no = st;
                refine(*s.cond, yes, true);
                refine(*s.cond, no, false);
                EvalResult cv = eval(*s.cond, st);
                if (cv.val.isSingleton()) {
                    ctx_.add("R2004", s.line, s.col,
                             cv.val.lo.v ? "else 分支不可达" : "if 分支不可达",
                             "条件恒为 " + std::to_string(cv.val.lo.v) + "。",
                             "删除多余分支或检查条件方向。", s.raw);
                }
                if (yes.reachable) {
                    for (const auto& c : s.body) exec(*c, yes);
                }
                if (no.reachable) {
                    if (s.alt.empty()) {
                        // 空 else，nothing to execute
                    } else {
                        for (const auto& c : s.alt) exec(*c, no);
                    }
                }
                st = joinStates(yes, no);
                return;
            }
            case Stmt::Kind::While: {
                ++ctx_.loops;
                State head = st;
                bool converged = false;
                for (int it = 0; it < ctx_.widen_limit; ++it) {
                    ++ctx_.iterations;
                    State body = head;
                    refine(*s.cond, body, true);
                    if (!body.reachable) {
                        converged = true;
                        break;
                    }
                    for (const auto& c : s.body) exec(*c, body);
                    State next = joinStates(head, body);
                    if (statesEqual(next, head)) {
                        converged = true;
                        break;
                    }
                    if (it + 1 >= ctx_.widen_limit) {
                        next = widenStates(head, next);
                        converged = statesEqual(next, head);
                    } else {
                        head = next;
                    }
                }
                if (!converged) {
                    ctx_.add("R2005", s.line, s.col,
                             "循环未收敛到有界区间",
                             "达到加宽上限后区间仍在变化。",
                             "给出显式循环上界或补充循环不变量。", s.raw);
                } else if (ctx_.narrow_limit > 0) {
                    State cur = head;
                    for (int it = 0; it < ctx_.narrow_limit; ++it) {
                        State body = cur;
                        refine(*s.cond, body, true);
                        if (!body.reachable) break;
                        for (const auto& c : s.body) exec(*c, body);
                        State next = narrowStates(cur, joinStates(cur, body));
                        if (statesEqual(next, cur)) break;
                        cur = next;
                    }
                    head = cur;
                }
                refine(*s.cond, head, false);
                st = head;
                return;
            }
            case Stmt::Kind::For: {
                ++ctx_.loops;
                if (s.init) execEvalOnly(*s.init, st);
                State head = st;
                bool converged = false;
                for (int it = 0; it < ctx_.widen_limit; ++it) {
                    ++ctx_.iterations;
                    State body = head;
                    refine(*s.cond, body, true);
                    if (!body.reachable) {
                        converged = true;
                        break;
                    }
                    for (const auto& c : s.body) exec(*c, body);
                    if (s.step) execEvalOnly(*s.step, body);
                    State next = joinStates(head, body);
                    if (statesEqual(next, head)) {
                        converged = true;
                        break;
                    }
                    if (it + 1 >= ctx_.widen_limit) {
                        next = widenStates(head, next);
                        converged = statesEqual(next, head);
                    } else {
                        head = next;
                    }
                }
                if (!converged) {
                    ctx_.add("R2005", s.line, s.col,
                             "循环未收敛到有界区间",
                             "for 循环达到加宽上限后区间仍在变化。",
                             "给出显式上界或补充不变量。", s.raw);
                }
                refine(*s.cond, head, false);
                st = head;
                return;
            }
        }
    }

    // for 的 init/step 在源码里写成表达式；这里只提取副作用赋值。
    void execEvalOnly(const Expr& e, State& st) {
        if (e.kind == Expr::Kind::Binary &&
            (e.op == "=" || e.op == "+=" || e.op == "-=" ||
             e.op == "*=" || e.op == "/=" || e.op == "%=") &&
            e.a && e.a->kind == Expr::Kind::Var && e.b) {
            const std::string& name = e.a->name;
            Interval rhs = eval(*e.b, st).val;
            Interval next = rhs;
            if (e.op == "+=") next = addIntervals(st.get(name), rhs).val;
            else if (e.op == "-=") next = subIntervals(st.get(name), rhs).val;
            else if (e.op == "*=") next = mulIntervals(st.get(name), rhs).val;
            else if (e.op == "/=") next = divIntervals(st.get(name), rhs).val;
            else if (e.op == "%=") next = modIntervals(st.get(name), rhs).val;
            st.set(name, next);
            st.uninit.erase(name);
            return;
        }
        if (e.kind == Expr::Kind::Var) return;
        eval(e, st);
    }
};

// ---------------------------------------------------------------------------
// 7. 报告与指标
// ---------------------------------------------------------------------------

struct Report {
    std::string file;
    Ctx ctx;
    bool ok = true;
    int top_statements = 0;

    int errorCount() const {
        int n = 0;
        for (const auto& f : ctx.findings) if (f.severity == "error") ++n;
        return n;
    }

    int warningCount() const {
        int n = 0;
        for (const auto& f : ctx.findings) if (f.severity == "warning") ++n;
        return n;
    }

    std::string text() const {
        std::ostringstream o;
        o << "=== MTG 整数范围证明 ===\n";
        o << "文件: " << file << "\n";
        o << "语句 " << ctx.statements << " / 循环 " << ctx.loops
          << " / 迭代 " << ctx.iterations << "\n";
        o << "已证明安全的运算: " << ctx.proved_safe
          << " / 未知: " << ctx.unknown_results << "\n";
        if (ctx.findings.empty()) {
            o << "发现: 0（没有可报告的问题）\n";
            return o.str();
        }
        o << "发现: " << ctx.findings.size()
          << "（error " << errorCount() << " / warning " << warningCount() << "）\n";
        std::vector<Ctx::Finding> fs = ctx.findings;
        std::stable_sort(fs.begin(), fs.end(), [](const Ctx::Finding& a, const Ctx::Finding& b) {
            if (a.line != b.line) return a.line < b.line;
            if (a.col != b.col) return a.col < b.col;
            return a.rule < b.rule;
        });
        for (const auto& f : fs) {
            o << "\n[" << f.rule << "] " << f.severity << " " << file
              << ":" << f.line << ":" << f.col << " " << f.message << "\n";
            if (!f.source.empty()) o << "    " << trimCopy(f.source) << "\n";
            o << "    证据: " << f.evidence << "\n";
            o << "    建议: " << f.suggestion << "\n";
        }
        return o.str();
    }

    std::string json() const {
        std::ostringstream o;
        o << "{\"file\":\"" << jsonEscape(file) << "\","
          << "\"ok\":" << (ok ? "true" : "false") << ","
          << "\"stats\":{\"statements\":" << ctx.statements
          << ",\"loops\":" << ctx.loops
          << ",\"iterations\":" << ctx.iterations
          << ",\"proved_safe\":" << ctx.proved_safe
          << ",\"unknown\":" << ctx.unknown_results << "},"
          << "\"findings\":[\n";
        for (size_t i = 0; i < ctx.findings.size(); ++i) {
            const auto& f = ctx.findings[i];
            o << "{\"rule\":\"" << jsonEscape(f.rule) << "\","
              << "\"severity\":\"" << jsonEscape(f.severity) << "\","
              << "\"line\":" << f.line << ",\"col\":" << f.col << ","
              << "\"message\":\"" << jsonEscape(f.message) << "\","
              << "\"evidence\":\"" << jsonEscape(f.evidence) << "\","
              << "\"suggestion\":\"" << jsonEscape(f.suggestion) << "\"}"
              << (i + 1 < ctx.findings.size() ? "," : "") << "\n";
        }
        o << "]}";
        return o.str();
    }
};

inline Report analyzeSource(const std::string& src, const std::string& file, const Ctx& options) {
    Report rep;
    rep.file = file;
    rep.ctx = options;
    rep.ctx.lines = splitLines(src);

    SourceParser parser(rep.ctx.lines);
    auto body = parser.parseAll();
    rep.top_statements = static_cast<int>(body.size());

    State st;
    Interpreter interp(rep.ctx);
    interp.run(body, st);

    rep.ok = rep.errorCount() == 0;
    return rep;
}

inline Report analyzeFile(const std::string& path, const Ctx& options) {
    std::ifstream in(path.c_str(), std::ios::binary);
    std::ostringstream buf;
    buf << in.rdbuf();
    return analyzeSource(buf.str(), path, options);
}

// ---------------------------------------------------------------------------
// 8. 命令行
// ---------------------------------------------------------------------------

inline void printUsage() {
    std::printf(
        "用法: mtg ranges <源文件> [选项]\n"
        "\n"
        "对整数表达式做编译期区间抽象解释，证明溢出安全 / 除零 / 断言。\n"
        "这是只读分析：不生成可执行文件，不修改源文件。\n"
        "\n"
        "选项:\n"
        "  --json              输出 JSON 报告\n"
        "  --widen=N           循环加宽迭代上限（默认 8，范围 2..64）\n"
        "  --narrow=N          收窄次数（默认 4，范围 0..16）\n"
        "  --severity=LEVEL    最低报告级别 error|warning|note（默认 note）\n"
        "  --disable=R2001     禁用某条规则（可重复）\n"
        "  --list              列出全部规则\n"
        "  --explain=ID        解释某条规则\n"
        "  --self-test         运行内建自检（不需要源文件）\n"
        "  --help              本帮助\n"
        "\n"
        "支持的语句（缩进 + 花括号，与 Wei / C 风格一致）:\n"
        "  x = <expr>;          assume(<expr>);   assert(<expr>);\n"
        "  if (<expr>) { ... } else { ... }\n"
        "  while (<expr>) { ... }\n"
        "  for (init; <expr>; step) { ... }\n"
        "  x++;  x--;  int x = <expr>;\n"
        "\n"
        "注意：本引擎只证明整数数值性质，不能替代 mtg check 的语法与类型检查。\n");
}

inline int listRules(bool json) {
    if (json) {
        std::printf("{\"rules\":[\n");
        const auto& rs = ruleCatalogue();
        for (size_t i = 0; i < rs.size(); ++i) {
            const Rule& r = rs[i];
            std::printf("{\"id\":\"%s\",\"title\":\"%s\",\"severity\":\"%s\","
                        "\"rationale\":\"%s\",\"suggestion\":\"%s\"}%s\n",
                        r.id, r.title, r.severity, r.rationale, r.suggestion,
                        i + 1 < rs.size() ? "," : "");
        }
        std::printf("]}\n");
        return 0;
    }
    std::printf("=== MTG 整数范围证明规则 ===\n");
    for (const Rule& r : ruleCatalogue()) {
        std::printf("%-6s %-8s %s%s\n", r.id, r.severity, r.title,
                    r.enabled_by_default ? "" : "（需显式启用）");
    }
    return 0;
}

inline int explainRule(const std::string& id) {
    const Rule* r = findRule(id);
    if (!r) {
        std::printf("未知规则: %s\n", id.c_str());
        return 2;
    }
    std::printf("[%s] %s（%s）\n", r->id, r->title, r->severity);
    std::printf("成因: %s\n", r->rationale);
    std::printf("修复: %s\n", r->suggestion);
    return 0;
}

inline int selfTest() {
    int failures = 0;
    auto check = [&](bool cond, const char* what) {
        if (!cond) {
            ++failures;
            std::printf("FAIL: %s\n", what);
        }
    };

    // 1. 格运算基本性质
    check(Interval::bottom().isBottom(), "bottom 判定");
    check(Interval::top().isTop(), "top 判定");
    check(Interval::finite(1, 5).join(Interval::finite(8, 9)) == Interval::finite(1, 9),
          "join 合并");
    check(Interval::finite(1, 9).meet(Interval::finite(3, 20)) == Interval::finite(3, 9),
          "meet 相交");
    check(Interval::finite(1, 9).meet(Interval::finite(20, 30)).isBottom(),
          "meet 空集");
    check(Interval::finite(0, 100).widen(Interval::finite(0, 10)).isTop(),
          "widen 上界放开");
    check(Interval::finite(0, 3).narrow(Interval::top()) == Interval::finite(0, 3),
          "narrow 收窄上界");

    // 2. 区间算术
    Arith add = addIntervals(Interval::finite(1, 5), Interval::finite(10, 20));
    check(add.val == Interval::finite(11, 25) && !add.may_overflow, "加法区间");
    Arith mul = mulIntervals(Interval::finite(-2, 3), Interval::finite(4, 5));
    check(mul.val == Interval::finite(-10, 15), "乘法区间");
    Arith div = divIntervals(Interval::finite(10, 20), Interval::finite(2, 4));
    check(div.val == Interval::finite(2, 10) && !div.div_by_zero, "除法区间");
    Arith dz = divIntervals(Interval::finite(1, 2), Interval::finite(-1, 1));
    check(dz.div_by_zero, "除零检测");
    Arith ovf = addIntervals(Interval::singleton(kI64Max), Interval::singleton(1));
    check(ovf.may_overflow, "溢出检测");
    Arith sh = shlIntervals(Interval::singleton(1), Interval::singleton(64));
    check(sh.bad_shift, "移位越界检测");

    // 3. 比较与布尔
    check(compareIntervals(Interval::finite(0, 3), Interval::finite(5, 9), "<").lo.v == 1,
          "比较必然真");
    check(compareIntervals(Interval::finite(0, 3), Interval::finite(5, 9), ">").lo.v == 0,
          "比较必然假");
    check(compareIntervals(Interval::finite(0, 3), Interval::finite(2, 9), "<").isSingleton() == false,
          "比较未知");
    check(andBooleans(Interval::singleton(0), Interval::boolean()).definitelyZero(),
          "布尔与短路");

    // 4. 表达式解析
    bool ok = false;
    auto e = parseExprText("1 + 2 * 3", 1, 1, &ok);
    check(ok && e != nullptr, "表达式解析成功");
    if (ok) {
        Ctx c;
        c.lines.push_back("1 + 2 * 3");
        Interpreter it(c);
        State st;
        EvalResult r = it.eval(*e, st);
        check(r.val == Interval::singleton(7), "乘法优先级");
    }
    bool ok2 = false;
    auto e2 = parseExprText("(1 + 2) * 3", 1, 1, &ok2);
    check(ok2 && e2 != nullptr, "括号解析");
    if (ok2) {
        Ctx c;
        Interpreter it(c);
        State st;
        EvalResult r = it.eval(*e2, st);
        check(r.val == Interval::singleton(9), "括号优先级");
    }

    // 5. 端到端：常量溢出
    Ctx c1;
    Report r1 = analyzeSource("x = 9223372036854775807 + 1;\n", "test1.wei", c1);
    bool hasOverflow = false;
    for (const auto& f : r1.ctx.findings) if (f.rule == "R2001") hasOverflow = true;
    check(hasOverflow, "端到端溢出诊断");

    // 6. 端到端：assume 之后除法安全
    Ctx c2;
    Report r2 = analyzeSource(
        "y = 10;\n"
        "assume(y >= 2);\n"
        "z = 100 / y;\n",
        "test2.wei", c2);
    bool hasDiv0 = false;
    for (const auto& f : r2.ctx.findings) if (f.rule == "R2002") hasDiv0 = true;
    check(!hasDiv0, "assume 收紧后无除零误报");

    // 7. 端到端：断言必然失败
    Ctx c3;
    Report r3 = analyzeSource(
        "a = 1;\n"
        "assert(a == 2);\n",
        "test3.wei", c3);
    bool hasFail = false;
    for (const auto& f : r3.ctx.findings) if (f.rule == "R2008") hasFail = true;
    check(hasFail, "断言必然失败");

    // 8. 端到端：循环收敛
    Ctx c4;
    Report r4 = analyzeSource(
        "i = 0;\n"
        "while (i < 10) {\n"
        "  i = i + 1;\n"
        "}\n"
        "assert(i >= 10);\n",
        "test4.wei", c4);
    bool hasUnproven = false;
    for (const auto& f : r4.ctx.findings) if (f.rule == "R2003") hasUnproven = true;
    check(!hasUnproven, "循环后断言可证明");

    // 9. 字符串转义
    check(jsonEscape("a\"b\\c") == "a\\\"b\\\\c", "JSON 转义");

    // 10. 规则目录完备性
    check(ruleCatalogue().size() >= 12, "规则数量");
    check(findRule("r2001") != nullptr, "规则大小写容错");
    check(findRule("R9999") == nullptr, "未知规则");

    if (failures == 0) {
        std::printf("MTG ranges self-test: ALL PASS\n");
        return 0;
    }
    std::printf("MTG ranges self-test: %d FAILURES\n", failures);
    return 1;
}

inline int run(int argc, char** argv) {
    Ctx opts;
    std::string file;
    bool json = false;
    bool wantSelfTest = false;
    bool wantList = false;
    bool wantHelp = false;
    std::string explainId;

    for (int i = 2; i < argc; ++i) {
        std::string a(argv[i]);
        if (a == "--help" || a == "-h") { wantHelp = true; continue; }
        if (a == "--json") { json = true; continue; }
        if (a == "--self-test") { wantSelfTest = true; continue; }
        if (a == "--list") { wantList = true; continue; }
        if (a.rfind("--explain=", 0) == 0) { explainId = a.substr(10); continue; }
        if (a.rfind("--widen=", 0) == 0) {
            int v = std::atoi(a.substr(8).c_str());
            if (v < 2 || v > 64) {
                std::printf("错误: --widen 必须在 2..64 之间\n");
                return 2;
            }
            opts.widen_limit = v;
            continue;
        }
        if (a.rfind("--narrow=", 0) == 0) {
            int v = std::atoi(a.substr(9).c_str());
            if (v < 0 || v > 16) {
                std::printf("错误: --narrow 必须在 0..16 之间\n");
                return 2;
            }
            opts.narrow_limit = v;
            continue;
        }
        if (a.rfind("--severity=", 0) == 0) {
            std::string v = lowerCopy(a.substr(11));
            if (v != "error" && v != "warning" && v != "note") {
                std::printf("错误: --severity 只接受 error / warning / note\n");
                return 2;
            }
            opts.severity_floor = v;
            continue;
        }
        if (a.rfind("--disable=", 0) == 0) {
            std::string id = a.substr(10);
            if (!findRule(id)) {
                std::printf("错误: 未知规则 %s\n", id.c_str());
                return 2;
            }
            std::string up = id;
            for (char& ch : up) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            opts.disabled.insert(up);
            continue;
        }
        if (!a.empty() && a[0] == '-') {
            std::printf("错误: ranges 未知选项 '%s'\n", a.c_str());
            return 2;
        }
        if (!file.empty()) {
            std::printf("错误: ranges 只接受一个源文件，收到多余的 '%s'\n", a.c_str());
            return 2;
        }
        file = a;
    }

    if (wantHelp) { printUsage(); return 0; }
    if (wantSelfTest) return selfTest();
    if (wantList) return listRules(json);
    if (!explainId.empty()) return explainRule(explainId);
    if (file.empty()) {
        std::printf("错误: ranges 缺少源文件参数\n");
        std::printf("示例: mtg ranges hello.wei --json\n");
        return 2;
    }

    std::ifstream probe(file.c_str(), std::ios::binary);
    if (!probe.good()) {
        std::printf("错误: 无法读取源文件 '%s'\n", file.c_str());
        return 2;
    }

    Report rep = analyzeFile(file, opts);
    if (json) {
        std::printf("%s\n", rep.json().c_str());
    } else {
        std::printf("%s", rep.text().c_str());
    }
    return rep.ok ? 0 : 1;
}

} // namespace wei_range

#endif // MTG_RANGE_ENGINE_H
