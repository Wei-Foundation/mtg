# MOD-003X — 任意精度整数（bigint.wei）

## 目的

验证 `bigint.wei` 标准库提供的任意精度有符号整数能在纯 Wei 源码下正确运算，
突破内建 `int`（64 位）与 `-wide`（128 位）的位宽上限。

## 输入

`gen.wei` 计算 `2^200`（远超 128 位），以 16 位 limb（基 2^16）表示：
- `Big::fromInt(a, 1)` 初始化
- 循环 200 次 `a = a + a`（经 `Big::add` + `Big::copy`）
- 输出有效 limb 数与最高 limb

依赖库 `bigint.wei` 与用例同目录，`import bigint;` 直接解析。

## 确定性期望

```
13
256
```

推理：`2^200 = 2^(12*16+8)`，故有效 limb 数 = 12+1 = 13，
最高 limb(12) = 2^8 = 256。这是纯整数运算的确定性结果，无浮点、无随机。

## 覆盖点

- 任意精度加法的进位链跨多个 limb
- 16 位 limb 归一化（每步取模 2^16、进位为 1）
- `Big::copy` 别名安全
- `Big::digits` / `Big::limb` 只读访问

## 判定

编译 `gen.wei` 并运行，stdout 逐行与 `expected.stdout` 完全一致、退出码 0 → PASS；
否则 FAIL。禁止放宽断言或注释检查。
