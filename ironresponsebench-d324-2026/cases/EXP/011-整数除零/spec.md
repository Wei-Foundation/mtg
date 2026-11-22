# EXP-011 整数除零

期望 stdout: `?`

```
do.emit::1 / 0;
```
> XFAIL 缺口: 运行期除零语义未定义 (EXP-011)

