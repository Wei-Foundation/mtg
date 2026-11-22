# CTL-007 for内continue

期望 stdout: `12`

```
create.int s = 0; for <i>; i <= 5; i++ { if (i == 3) { continue; } s = s + i; } do.emit::s;
```
