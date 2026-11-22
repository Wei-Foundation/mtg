# CTL-014 return提前返回

期望 stdout: `42`

```
create.mod F::g().int { return 42; }
create.mod Main::main() { do.emit::F::g(); }
```
