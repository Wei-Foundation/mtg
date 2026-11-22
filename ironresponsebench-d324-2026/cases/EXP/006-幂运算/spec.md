# EXP-006 幂运算

期望 stdout: `1024`

```
do.emit::2 ^ 10;
```
> XFAIL 缺口: ^ 是 XOR 非幂; 无 pow 内建 (main.cpp:1968 builtinNames)

