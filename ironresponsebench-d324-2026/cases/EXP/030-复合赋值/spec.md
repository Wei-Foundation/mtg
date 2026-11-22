# EXP-030 复合赋值

期望 stdout: `6`

```
create.int a = 1; a += 5; do.emit::a;
```
> XFAIL 缺口: 语法层无 +=, E0103 (main.cpp lexer/parser)

