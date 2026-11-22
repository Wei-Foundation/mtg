# FN-002 单参

期望 stdout: `6`

```
create.mod F::g(int a).int { return a + 1; }
create.mod Main::main() { do.emit::F::g(5); }
```
