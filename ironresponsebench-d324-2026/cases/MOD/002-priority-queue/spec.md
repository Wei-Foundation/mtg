# MOD-002X 二叉堆优先队列

## 目的

验证 Wei 标准库 `pq.wei` 的最大堆优先队列语义：插入任意顺序的 5 个整数后，
`size` / `top` / `pop` 的行为必须符合最大堆规约。

## 期望 stdout

```
5
9
9
7
5
2
1
1
```

语义分解：

1. `5` — 插入 5 个元素后 size 为 5
2. `9` — top 为最大值 9
3. `9,7,5,2,1` — 五次 pop 按降序返回全部元素
4. `1` — pop 空后 empty 为真

## 覆盖点

- `PQ::alloc` 堆内存分配与 size 初始化
- `PQ::push` 上滤（sift-up）维持最大堆性质
- `PQ::top` 读根
- `PQ::pop` 下滤（sift-down）与末元素回迁
- `PQ::size` / `PQ::empty` 边界
- `PQ::free` 释放，无内存泄漏警告
- 中文别名模块 `优先队列::建/推/大小/顶/弹/零素/回收` 等价于 `PQ::*`
  （默认 / zh / wenyan 三模式均验证）

## 源码位置

- 库：`doc/wei-examples/pq.wei`（用例目录内有同内容副本 `pq.wei`）
- 英文演示：`doc/wei-examples/pq_demo.wei`
- 中文演示：`doc/wei-examples/pq_zh_demo.wei`

## 已知限制（非本用例失败）

- `ptr` 索引结果不能直接参与算术，须先存入 `int` 临时变量；库内已全部按此写法。
- 中文模式规范化层为子串替换，中文标识符中含 `空` 会被改成 `null`；
  判空接口因此命名为 `零素` 而非 `已空`。
