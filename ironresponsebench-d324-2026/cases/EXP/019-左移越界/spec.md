# EXP-019 左移越界

期望 stdout: `?`

```
do.emit::1 << 64;
```
> XFAIL 缺口: 移位>=位宽行为未定义 (EXP-019)

