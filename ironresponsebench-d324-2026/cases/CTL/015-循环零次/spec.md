# CTL-015 循环零次

期望 stdout: `0`

```
create.int s = 0; create.int i = 5; while (i < 5) { s = s + 1; i++; } do.emit::s;
```
