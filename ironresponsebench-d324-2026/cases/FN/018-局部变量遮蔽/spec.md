# FN-018 局部变量遮蔽

期望 stdout: `1`

```
create.mod Main::main() { create.int a = 1; do.emit::a; }
```
