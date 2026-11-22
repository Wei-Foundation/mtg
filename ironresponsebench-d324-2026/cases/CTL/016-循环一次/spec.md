# CTL-016 循环一次

期望 stdout: `1`

```
create.int s = 0; for <i>; i <= 1; i++ { s = s + 1; } do.emit::s;
```
