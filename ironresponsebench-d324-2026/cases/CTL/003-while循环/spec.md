# CTL-003 while循环

期望 stdout: `10`

```
create.int s = 0; create.int i = 0; while (i < 5) { s = s + i; i++; } do.emit::s;
```
