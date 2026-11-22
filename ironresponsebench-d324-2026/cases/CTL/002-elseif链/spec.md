# CTL-002 else if链

期望 stdout: `2`

```
create.int x = 0; if (0 == 1) { x = 1; } else { if (1 == 1) { x = 2; } } do.emit::x;
```
