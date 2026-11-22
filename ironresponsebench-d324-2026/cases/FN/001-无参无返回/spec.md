# FN-001 无参无返回

期望 stdout: `1`

```
create.mod F::g() { do.emit::1; }
create.mod Main::main() { F::g(); }
```
