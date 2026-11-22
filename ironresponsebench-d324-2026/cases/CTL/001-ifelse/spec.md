# CTL-001 if/else

期望 stdout: `10`

```
create.int x = 0; if (1 == 1) { x = 10; } else { x = 20; } do.emit::x;
```
