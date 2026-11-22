# FN-005 返回整数

期望 stdout: `7`

```
create.mod F::g().int { return 7; }
create.mod Main::main() { do.emit::F::g(); }
```
