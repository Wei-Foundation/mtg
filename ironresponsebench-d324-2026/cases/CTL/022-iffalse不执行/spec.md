# CTL-022 if(false)不执行

期望 stdout: `9`

```
create.int x = 9; if (1 == 2) { x = 0; } do.emit::x;
```
