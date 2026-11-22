# FN-003 多参

期望 stdout: `6`

```
create.mod F::g(int a, int b, int c).int { return a + b + c; }
create.mod Main::main() { do.emit::F::g(1,2,3); }
```
