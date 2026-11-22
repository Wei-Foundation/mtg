# EXP-027 三元表达式

期望 stdout: `2`

```
do.emit::(1 ? 2 : 3);
```
> XFAIL 缺口: 语法层无 ?: 三元, E0103 (main.cpp lexer/parser)

