# EXP-012 浮点除零

期望 stdout: `?`

```
do.emit::1.0 / 0.0;
```
> XFAIL 缺口: 浮点除零 IEEE 语义未确定性实现 (EXP-012)

