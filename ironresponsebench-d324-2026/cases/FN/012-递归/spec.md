# FN-012 递归

期望 stdout: `120`

```
create.mod F::f(int n).int { if (n <= 1) { return 1; } return n * F::f(n - 1); }
create.mod Main::main() { do.emit::F::f(5); }
```
