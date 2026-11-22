# CTL-006 for内break

期望 stdout: `6`

```
create.int s = 0; for <i>; i <= 10; i++ { if (i == 4) { break; } s = s + i; } do.emit::s;
```
