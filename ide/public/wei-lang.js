/* Wei Studio - language definition (wei27 / 中文 / 文言).
 * Extracted from src/main.cpp kEngKws, kCjkKws, kChineseRules, kClassicalRules.
 * No dependencies. Exposes window.WEI.
 */
(function (global) {
  'use strict';

  /* ---------------- keyword tables ---------------- */

  const KW_CORE = `create func int bool double char omni ptr if else for while loop return
true false null require stat mod emit part access adv public private struct do recv
newline outlb match auto compiletime tuple type co async await macro contract import
from as and or not is in of when then forall exists cast typeof sizeof new delete own
i8 i16 i32 i64 u8 u16 u32 u64 f32 f64 export pub package use declare define init
deinit self super root extern static asm try catch throw const defer inline union
switch case default enum lambda ref mut move alignof alignas volatile operator
thread lock atomic trait impl mixin protocol with compose embed extend derive
reflect link lib library dynamic feature cfg has version platform arch build
target annotate attribute deprecated moduleinfo meta doc signature header forward
depends provides expose internal hidden fileprivate moduleprivate open final sealed
qualified unqualified importall reexport entry teardown outer break continue yield`
    .trim().split(/\s+/);

  const TYPES = new Set(['int', 'bool', 'double', 'char', 'omni', 'ptr', 'tuple', 'func',
    'i8', 'i16', 'i32', 'i64', 'u8', 'u16', 'u32', 'u64', 'f32', 'f64', 'auto']);
  const LITERALS = new Set(['true', 'false', 'null', 'outlb', 'newline', 'Result', 'Ok', 'Err']);
  const BUILTINS = ['__command_line', '__exit', '__byte_at', '__store_byte', '__rt_alloc',
    '__rt_free', '__read_file', '__write_file', '__file_open', '__file_close', '__file_write',
    '__mulhi', '__umulhi', '__mullo', '__umullo', '__addc', '__subb', '__thread'];

  const ZH_WORDS = `创建 函数 整型 浮点 布尔 文本 万能 指针 如果 否则 遍历 循环 重复 返回
真 假 包含 统计 模块 部件 访问 高级 结构 空 换行 匹配 公开 私有 自动 编译期 元组 类型
协程 异步 等待 宏 契约 导入 来自 作为 与 或 非 是 在 的 当 则 对所有 存在 转换
类型Of 大小Of 新建 释放 让出 产出 输出 输入 加以 減以 乘以 除以 加 減 减 乘 除
取餘 取余 餘 余 不等於 不等于 不大於 不小于 大於 大于 小於 小于 等於 等于
。 ， 、 「 」 『 』`.trim().split(/\s+/);

  const WY_WORDS = `吾有一數 吾有一術 吾有一爻 吾有一浮 吾有一言 吾有一物 吾有一指 吾有一元
今有一數 今有一術 今有一爻 今有一浮 今有一言 今有一物 今有一指 今有一元 吾有 今有
一數 一術 一爻 一浮 一言 一物 一指 一元 名之曰 曰 其值為 其值为 為是 為 为 乃
若非 若 否則也 否則 否则 不然 抑或 每當 當 当 遍歷 遍历 遍 凡有 凡是 凡
其中有 中有 其有 止於此 歸 归 還 还 書之 書 书 輸出 输出 輸入 输入 取入
且 或 非 陽 陰 真 假 加以 減以 乘以 除以 加 減 减 乘 除 取餘 取余 餘 余
不大於 不小于 大於 大于 小於 小于 不等於 不等于 等於 等于 至 到 模塊 模块
之 者 也 焉 矣 其 此 而 於 于 負 负 。 ， 、 「 」 『 』`.trim().split(/\s+/);

  const ZH_TYPES = new Set(['整型', '浮点', '布尔', '文本', '万能', '指针', '元组', '函数', '一數', '一術', '一爻', '一浮', '一言', '一物', '一指', '一元']);
  const ZH_BUILTINS = new Set(['输出', '輸出', '输入', '輸入', '换行', '书', '書', '取入']);
  const PUNCT_CJK = new Set(['。', '，', '、', '「', '」', '『', '』']);

  // Longest match first, so 吾有一數 wins over 吾有, 否則也 over 否則.
  const dialectWords = (words) => [...new Set(words)].sort((a, b) => b.length - a.length);
  const ZH = dialectWords(ZH_WORDS);
  const WY = dialectWords(WY_WORDS);
  const KW_SET = new Set(KW_CORE);

  const OPERATORS = ['::', '>=', '<=', '==', '!=', '++', '--', '+=', '-=', '*=', '/=', '%=',
    '&&', '||', '<<', '>>', '..', '->', '=>', '?', '+', '-', '*', '/', '%', '=', '<', '>',
    '!', '&', '|', '^', '~', ':', ';', ',', '.', '(', ')', '{', '}', '[', ']', '@', '#', '$'];

  /* ---------------- tokenizer ---------------- */

  const escapeHtml = (s) => s.replace(/[&<>"']/g, (c) =>
    ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const isAsciiIdentStart = (c) => /[A-Za-z_]/.test(c);
  const isAsciiIdent = (c) => /[A-Za-z0-9_]/.test(c);
  const isCjk = (c) => /[\u3000-\u303f\u3400-\u9fff\uf900-\ufaff\uff00-\uffef]/.test(c);
  const isDigit = (c) => /[0-9]/.test(c);

  function classifyWord(w, dialect) {
    if (KW_SET.has(w)) return TYPES.has(w) ? 'type' : (LITERALS.has(w) ? 'builtin' : 'keyword');
    // ASCII words that are not keywords are plain identifiers, in every dialect.
    if (!/[\u3000-\u303f\u3400-\u9fff\uff00-\uffef]/.test(w)) return 'ident';
    if (dialect === 'zh') {
      if (ZH_TYPES.has(w)) return 'type';
      if (ZH_BUILTINS.has(w) || PUNCT_CJK.has(w)) return 'builtin';
      return 'keyword';
    }
    if (dialect === 'wenyan') {
      if (ZH_TYPES.has(w)) return 'type';
      if (PUNCT_CJK.has(w)) return 'punct';
      return 'keyword';
    }
    return 'ident';
  }

  /** Returns [{t:'type', v:'text'}] with newline tokens kept as plain text. */
  function tokenize(code, dialect) {
    const out = [];
    const words = dialect === 'zh' ? ZH : dialect === 'wenyan' ? WY : [];
    const maxLen = words.reduce((m, w) => Math.max(m, w.length), 0);
    let i = 0;
    const push = (t, v) => { if (v) out.push({ t, v }); };

    while (i < code.length) {
      const c = code[i];
      if (c === '\n') { push('plain', '\n'); i++; continue; }
      if (c === '\r') { push('plain', '\r'); i++; continue; }
      if (c === ' ' || c === '\t') {
        let j = i + 1;
        while (j < code.length && (code[j] === ' ' || code[j] === '\t')) j++;
        push('plain', code.slice(i, j)); i = j; continue;
      }
      if (c === '/' && code[i + 1] === '/') {
        let j = i;
        while (j < code.length && code[j] !== '\n') j++;
        push('comment', code.slice(i, j)); i = j; continue;
      }
      if (c === '"' || c === "'") {
        const quote = c; let j = i + 1;
        while (j < code.length) {
          if (code[j] === '\\') { j += 2; continue; }
          if (code[j] === quote) { j++; break; }
          if (code[j] === '\n') break;
          j++;
        }
        push('string', code.slice(i, j)); i = j; continue;
      }
      if (isDigit(c)) {
        let j = i + 1;
        while (j < code.length && /[0-9a-fA-FxX._]/.test(code[j])) j++;
        push('number', code.slice(i, j)); i = j; continue;
      }
      if (isAsciiIdentStart(c)) {
        let j = i + 1;
        while (j < code.length && isAsciiIdent(code[j])) j++;
        const w = code.slice(i, j);
        let type = classifyWord(w, dialect);
        if (w.startsWith('__')) type = 'builtin';
        if (type === 'ident' && (code[j] === '(' || (code.slice(j, j + 2) === '::' && /^\w+\s*\(/.test(code.slice(j + 2, j + 40))))) type = 'func';
        push(type, w); i = j; continue;
      }
      if (isCjk(c)) {
        let matched = null;
        if (words.length) {
          for (let len = Math.min(maxLen, code.length - i); len >= 1; len--) {
            const cand = code.substr(i, len);
            if (words.includes(cand)) { matched = cand; break; }
          }
        }
        if (matched) {
          push(classifyWord(matched, dialect), matched);
          i += matched.length; continue;
        }
        // CJK identifier run (variables like 甲 / 雷區). Classical Chinese
        // numerals are values, not names.
        let j = i + 1;
        while (j < code.length && /[\u3400-\u9fff]/.test(code[j])) j++;
        const run = code.slice(i, j);
        const numeral = dialect === 'wenyan' && /^[零一二三四五六七八九十百千萬万兩两]+$/.test(run);
        push(numeral ? 'number' : 'ident', run); i = j; continue;
      }
      const op = OPERATORS.find((o) => code.startsWith(o, i));
      if (op) {
        push(op === '(' || op === ')' || op === '{' || op === '}' || op === '[' || op === ']' || op === ';' || op === ',' || op === '.' ? 'punct' : 'op', op);
        i += op.length; continue;
      }
      push('plain', c); i++;
    }
    return out;
  }

  /** Array of HTML strings, one per source line (no newline characters inside). */
  function highlightLines(code, dialect) {
    const tokens = tokenize(code, dialect);
    const lines = [''];
    for (const tk of tokens) {
      if (tk.v === '\n') { lines.push(''); continue; }
      const v = tk.v.replace(/\r/g, '');
      if (!v) continue;
      const cls = tk.t === 'plain' ? '' : ' class="tk-' + tk.t + '"';
      lines[lines.length - 1] += cls ? '<span' + cls + '>' + escapeHtml(v) + '</span>' : escapeHtml(v);
    }
    // trailing space keeps empty last line visible
    return lines.map((l) => l || '\u200b');
  }

  /* ---------------- completions / snippets ---------------- */

  const SNIPPETS = [
    { label: 'Hello World', detail: '最小可运行程序 · wei27', dialect: 'wei27',
      text: 'create.mod Main::main() {\n    do.emit::"Hello, World!";\n}\n' },
    { label: '数组求和', detail: 'for + 数组 · wei27', dialect: 'wei27',
      text: 'create.mod Main::main() {\n    create.int n = 5;\n    create.int squares[5];\n\n    for <i>; i <= n; i++ {\n        squares[i - 1] = i * i;\n    }\n\n    for <i>; i <= n; i++ {\n        do.emit::squares[i - 1];\n    }\n}\n' },
    { label: 'Result 与 ?', detail: '错误传播链 · wei27', dialect: 'wei27',
      text: 'create.mod Math::div(int a, int b).Result {\n    if (b == 0) { return -7; }\n    return a / b;\n}\n\ncreate.mod Math::safe(int a, int b).Result {\n    create.int v = Math::div(a, b)?;\n    return v + 100;\n}\n\ncreate.mod Main::main().Result {\n    create.int v = Math::safe(20, 0)?;\n    do.emit::v;\n    return 0;\n}\n' },
    { label: '模块与部件', detail: 'part 成员访问 · wei27', dialect: 'wei27',
      text: 'create.mod Demo {\n    part calc {\n        int base = 40;\n        int extra = 2;\n    }\n}\n\ncreate.mod Main::main() {\n    do.emit::Demo>calc.base;\n    do.emit::Demo>calc.extra;\n}\n' },
    { label: '函数与递归', detail: 'create.func · wei27', dialect: 'wei27',
      text: 'create.mod Math::fact(int n).int {\n    if (n <= 1) { return 1; }\n    return n * Math::fact(n - 1);\n}\n\ncreate.mod Main::main() {\n    do.emit::Math::fact(6);\n}\n' },
    { label: '中文 Hello', detail: '中文方言 · zh', dialect: 'zh',
      text: '创建.模块 Main::main() {\n    创建.整型 n = 3;\n    输出 "你好，维语言！";\n    输出 n;\n}\n' },
    { label: '文言 Hello', detail: '文言方言 · wenyan', dialect: 'wenyan',
      text: 'create.mod Main::main() {\n    吾有一數 曰甲。其值為十。書之甲。\n}\n' },
  ];

  function completions(prefix, dialect, code) {
    const p = (prefix || '').toLowerCase();
    const seen = new Set();
    const list = [];
    const add = (label, insert, detail, kind, score, labelOnly) => {
      const ins = insert == null ? label : insert;
      const key = label + '|' + ins;
      if (seen.has(key)) return;
      seen.add(key);
      if (p && !label.toLowerCase().startsWith(p) && (labelOnly || !ins.toLowerCase().startsWith(p))) return;
      list.push({ label, insert: ins, detail, kind, score });
    };

    for (const w of KW_CORE) add(w, null, TYPES.has(w) ? '类型' : '关键字', 'keyword', 3);
    for (const w of BUILTINS) add(w, null, '内置函数', 'builtin', 4);
    if (dialect === 'zh') for (const w of ZH) if (!PUNCT_CJK.has(w)) add(w, null, '中文关键字', 'keyword', 3);
    if (dialect === 'wenyan') for (const w of WY) if (!PUNCT_CJK.has(w)) add(w, null, '文言关键字', 'keyword', 3);
    for (const s of SNIPPETS) add(s.label, s.text, s.detail, 'snippet', 5, true);

    // identifiers already used in this file
    const ids = {};
    (code.match(/[A-Za-z_]\w*/g) || []).forEach((w) => { ids[w] = (ids[w] || 0) + 1; });
    for (const w of Object.keys(ids)) {
      if (KW_SET.has(w) || w.length < 2) continue;
      add(w, null, '本文档标识符 · ' + ids[w] + ' 次', 'ident', 2);
    }
    list.sort((a, b) => {
      const ap = a.label.toLowerCase().startsWith(p) ? 0 : 1;
      const bp = b.label.toLowerCase().startsWith(p) ? 0 : 1;
      return ap - bp || b.score - a.score || a.label.localeCompare(b.label);
    });
    return list.slice(0, 60);
  }

  /* ---------------- outline ---------------- */

  function outline(code) {
    const out = [];
    const patterns = [
      /^\s*create\.mod\s+([\w:.]+)\s*\(/,
      /^\s*create\.func\s+([\w:.]+)\s*\(/,
      /^\s*创建\.模块\s+([\w:.]+)\s*\(/,
      /^\s*创建\.函数\s+([\w:.]+)\s*\(/,
      /^\s*函数\s+([\w:.]+)\s*\(/,
      /^\s*吾有一術\s+曰?([\u3400-\u9fff\w]+)/,
      /^\s*part\s+([\w]+)/,
      /^\s*部件\s+([\u3400-\u9fff\w]+)/,
    ];
    const lines = code.split(/\r?\n/);
    lines.forEach((line, idx) => {
      for (const re of patterns) {
        const m = line.match(re);
        if (m) {
          out.push({ name: m[1], line: idx + 1, kind: /part|部件/.test(line) ? 'part' : 'func', text: line.trim() });
          break;
        }
      }
    });
    return out;
  }

  global.WEI = {
    KW_CORE, TYPES, BUILTINS, ZH_WORDS, WY_WORDS, SNIPPETS,
    tokenize, highlightLines, completions, outline, escapeHtml,
  };
})(window);
