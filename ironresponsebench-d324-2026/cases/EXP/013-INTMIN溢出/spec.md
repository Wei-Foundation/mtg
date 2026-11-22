# EXP-013 INT_MIN溢出

期望 stdout: `?`

```
do.emit::-9223372036854775807 / -1;
```
> XFAIL 缺口: 整数溢出 wrap/panic 未定义 (EXP-013)

