# 把 Wei 注册进 GitHub linguist —— 提交材料

这一步是让 GitHub 语言条出现 `Wei` 的**唯一**途径。GitHub 只认
[github/linguist](https://github.com/github/linguist) 里 `lib/linguist/languages.yml`
的语言表，仓库内的 `.gitattributes`、`.github/linguist.yml` 都改不了它。

## 目录内容

| 文件 | 用途 |
| --- | --- |
| `wei.tmLanguage.json` | TextMate 语法，决定高亮；PR 时必须提供 |
| `languages.yml.snippet` | 要粘进 linguist `languages.yml` 的条目 |
| `samples/bootstrap-excerpt.wei` | 样例（取自 `src/bootstrap.wei` 前 80 行，覆盖声明/调用/循环） |
| `samples/saolei.wenyan.wei` | 样例（真实程序，文言编程，311 行） |

## 提交步骤

1. **先建语法仓库**（linguist 的语法文件不直接收，`grammars.yml` 里引用独立仓库）
   新建公开仓库 `Wei-Foundation/wei-grammar`，放入：
   - `syntaxes/wei.tmLanguage.json`（就是本目录那个文件）
   - `package.json`（`"name": "wei-grammar"`, `"contributes": {"languages": [...], "grammars": [...]}`,
     `"engines": {"vscode": "^1.0.0"}`）
   - `README.md` 一句说明

2. **fork github/linguist**，克隆到本地，然后：

   ```bash
   # 脚本会交互式创建语言条目与 samples 目录
   script/add-language Wei
   ```

   或者手工做三件事：
   - 把 `languages.yml.snippet` 粘进 `lib/linguist/languages.yml`（按字母序）
   - 在 `grammars.yml` 的 `- https://github.com/Wei-Foundation/wei-grammar` 段落下加
     `  - source.wei`
   - 把 `samples/` 两个 `.wei` 复制进 `samples/Wei/`

3. **跑校验**

   ```bash
   bundle install
   bundle exec rake test        # 全量很慢，至少跑 script/validate-grammar
   script/validate-grammars
   ```

4. **提 PR**，标题 `Add Wei language`，正文写清楚：语言用途（编译器的自举源码）、
   仓库地址（https://github.com/Wei-Foundation/mtg）、代码量（69,230 行 / 1.85 MB）。

## 现实预期

- **周期**：由 GitHub 员工人工 review，通常几周到几个月，不是当天能生效。
- **真正的门槛不是代码量，是公开使用面**：他们要求这门语言在 GitHub 上有一定数量
  的公开仓库和文件在用。现在全站 `.wei` 只有本仓库 2 个文件，**这一关可能被打回**。
  想提高通过率，先让 `.wei` 在更多公开仓库里出现（示例集、教学项目、模板仓库）。
- 合并进 linguist 并随 GitHub 发布后，语言条才会出现 `Wei`，届时按当前体量约 45%。

## 不想等 PR 的临时方案（诚实起见：这是伪装）

在 `.gitattributes` 里写：

```gitattributes
*.wei linguist-language=C++
```

`.wei` 会被并入 C++ 统计，语言条会显示 C++ 从 52% 涨到 97% —— **看不出是你写的**。
不推荐，仅列出供决策。
