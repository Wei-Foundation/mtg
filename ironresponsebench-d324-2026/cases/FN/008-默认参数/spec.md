# FN-008 默认参数

期望 stdout: `5`

```
create.mod F::g(int a, int b).int { return a + b; }
create.mod Main::main() { do.emit::F::g(5); }
```
> XFAIL 缺口: 语法层无默认参数 (main.cpp parser)

