# CTL-005 for计数

期望 stdout: `15`

```
create.int s = 0; for <i>; i <= 5; i++ { s = s + i; } do.emit::s;
```
