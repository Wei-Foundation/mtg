# FN-013 互递归

期望 stdout: `1`

```
create.mod F::even(int n).int { if (n == 0) { return 1; } return F::odd(n - 1); }
create.mod F::odd(int n).int { if (n == 0) { return 0; } return F::even(n - 1); }
create.mod Main::main() { do.emit::F::even(10); }
```
