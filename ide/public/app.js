/* Wei Studio - front-end logic. Depends on wei-lang.js (window.WEI). */
(function () {
  'use strict';

  const $ = (id) => document.getElementById(id);
  const api = async (url, opts) => {
    const r = await fetch(url, opts);
    const data = await r.json().catch(() => ({ error: '响应不是 JSON' }));
    if (!r.ok || data.error) throw new Error(data.error || ('HTTP ' + r.status));
    return data;
  };
  const esc = (s) => WEI.escapeHtml(String(s == null ? '' : s));
  const store = {
    get() { try { return JSON.parse(localStorage.getItem('wei-studio-v2') || 'null'); } catch (_) { return null; } },
    set(v) { try { localStorage.setItem('wei-studio-v2', JSON.stringify(v)); } catch (_) {} },
  };
  const LINE_H = 21, PAD_T = 10, PAD_L = 16;
  const HELLO = 'create.mod Main::main() {\n    do.emit::"Hello, World!";\n}\n';

  const S = {
    info: null, examples: [], files: [], tabs: [], active: null, uid: 1,
    options: { target: 'win64', check: '', flags: ['--verbose'] },
    theme: 'light', diagnostics: [], lastResult: null, busy: false,
    exampleFilter: '', acItems: [], acIndex: 0, acFrom: 0, acTo: 0,
    findIndex: -1, findHits: [],
  };

  /* ---------------- state ---------------- */

  function loadState() {
    const st = store.get();
    if (st && Array.isArray(st.tabs) && st.tabs.length) {
      S.tabs = st.tabs.map((t) => ({ ...t, dirty: !!t.dirty }));
      S.active = st.active && S.tabs.some((t) => t.id === st.active) ? st.active : S.tabs[0].id;
      S.uid = st.uid || S.tabs.length + 1;
      S.options = Object.assign(S.options, st.options || {});
      if (Array.isArray(S.options.flags)) S.options.flags = S.options.flags.filter((f) => f !== '');
    } else {
      const id = newId();
      S.tabs = [{ id, name: 'hello.wei', scope: 'workspace', content: HELLO, std: 'wei27',
        dirty: false, expected: null, exit: 0, stdin: '', label: '' }];
      S.active = id;
    }
    S.theme = (st && st.theme) || 'light';
    document.documentElement.dataset.theme = S.theme;
  }
  function saveState() {
    store.set({ tabs: S.tabs.map((t) => ({ ...t })), active: S.active, uid: S.uid,
      options: S.options, theme: S.theme });
  }
  const newId = () => 't' + (S.uid++);
  const tab = () => S.tabs.find((t) => t.id === S.active);

  let toastTimer;
  function toast(msg, kind) {
    const el = $('toast');
    el.textContent = msg;
    el.className = 'toast' + (kind ? ' ' + kind : '');
    el.hidden = false;
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { el.hidden = true; }, 2600);
  }
  function setStatus(text, kind) {
    const led = $('stStatus');
    led.innerHTML = '<i class="led' + (kind ? ' ' + kind : '') + '"></i> ' + esc(text);
  }

  /* ---------------- tabs ---------------- */

  function renderTabs() {
    $('tabs').innerHTML = S.tabs.map((t) =>
      '<div class="tab' + (t.id === S.active ? ' active' : '') + '" data-id="' + t.id + '" title="' + esc(t.name) + '">' +
      '<span class="nm">' + esc(t.name) + '</span>' +
      (t.dirty ? '<span class="dirty" title="未保存">•</span>' : '') +
      '<span class="x" data-close-tab="' + t.id + '" title="关闭">×</span></div>').join('');
    const t = tab();
    $('crumb').textContent = t ? (t.scope === 'example' ? '示例库 / ' : 'ide/workspace / ') + t.name : '';
  }

  function openTab(opts) {
    const existing = S.tabs.find((t) => t.name === opts.name && t.scope === opts.scope);
    if (existing) {
      Object.assign(existing, opts, { id: existing.id, dirty: false });
      S.active = existing.id;
    } else {
      const id = newId();
      S.tabs.push({ id, name: opts.name, scope: opts.scope || 'workspace', content: opts.content || '',
        std: opts.std || 'wei27', dirty: false, expected: opts.expected == null ? null : opts.expected,
        exit: opts.exit == null ? 0 : opts.exit, stdin: opts.stdin || '' });
      S.active = id;
    }
    setEditor(tab().content);
    syncDialectUI();
    renderTabs(); refreshEditor(); showExampleCard(tab());
    saveState();
  }

  function closeTab(id) {
    const t = S.tabs.find((x) => x.id === id);
    if (!t) return;
    if (t.dirty && !confirm('「' + t.name + '」有未保存的修改，仍要关闭吗？')) return;
    S.tabs = S.tabs.filter((x) => x.id !== id);
    if (!S.tabs.length) {
      const nid = newId();
      S.tabs.push({ id: nid, name: 'hello.wei', scope: 'workspace', content: HELLO,
        std: 'wei27', dirty: false, expected: null, exit: 0, stdin: '' });
    }
    if (S.active === id) S.active = S.tabs[S.tabs.length - 1].id;
    setEditor(tab().content);
    syncDialectUI(); renderTabs(); refreshEditor(); showExampleCard(tab()); saveState();
  }

  /* ---------------- editor ---------------- */

  const editor = $('editor');
  const highlight = $('highlight');
  const gutterInner = $('gutterInner');
  const errorLayer = document.createElement('div');
  errorLayer.style.cssText = 'position:absolute;inset:0;z-index:0;pointer-events:none;overflow:hidden';
  $('codeWrap').insertBefore(errorLayer, $('currentLine'));

  function setEditor(text) {
    editor.value = text || '';
    editor.setSelectionRange(0, 0);
    editor.scrollTop = 0; editor.scrollLeft = 0;
  }

  let rafPending = false;
  function refreshEditor() {
    if (rafPending) return;
    rafPending = true;
    requestAnimationFrame(() => {
      rafPending = false;
      const t = tab(); if (!t) return;
      const code = editor.value;
      t.content = code;
      const lines = WEI.highlightLines(code, t.std);
      highlight.innerHTML = lines.join('\n');
      const errs = new Set(S.diagnostics.filter((d) => d.line > 0).map((d) => d.line));
      gutterInner.innerHTML = lines.map((_, i) =>
        '<div class="gln' + (errs.has(i + 1) ? ' has-error' : '') + '" data-ln="' + (i + 1) + '">' + (i + 1) + '</div>').join('');
      renderErrorLayer(errs);
      updateCursor(); syncScroll(); renderOutline(); renderTabs();
      $('stLines').textContent = lines.length + ' 行 · ' + code.length + ' 字符';
      saveState();
    });
  }

  function renderErrorLayer(errs) {
    errorLayer.innerHTML = [...errs].map((ln) =>
      '<div style="position:absolute;left:0;right:0;height:' + LINE_H + 'px;top:' +
      ((ln - 1) * LINE_H + PAD_T) + 'px;background:var(--red-soft);box-shadow:inset 2px 0 var(--red);opacity:.75"></div>').join('');
  }

  function caretLineCol() {
    const upto = editor.value.slice(0, editor.selectionStart);
    const parts = upto.split('\n');
    return { line: parts.length, col: parts[parts.length - 1].length + 1, before: parts[parts.length - 1] };
  }

  function updateCursor() {
    const { line, col } = caretLineCol();
    $('currentLine').style.top = ((line - 1) * LINE_H + PAD_T) + 'px';
    [...gutterInner.children].forEach((el, i) => el.classList.toggle('active', i + 1 === line));
    $('stPos').textContent = '行 ' + line + ', 列 ' + col;
  }

  function syncScroll() {
    const top = editor.scrollTop, left = editor.scrollLeft;
    highlight.scrollTop = top; highlight.scrollLeft = left;
    gutterInner.style.transform = 'translateY(' + (-top) + 'px)';
    errorLayer.style.transform = 'translateY(' + (-top) + 'px)';
    $('currentLine').style.transform = 'translateY(' + (-top) + 'px)';
  }

  function jumpTo(line, col) {
    const t = tab(); if (!t) return;
    const lines = editor.value.split('\n');
    const ln = Math.max(1, Math.min(line || 1, lines.length));
    let pos = 0;
    for (let i = 0; i < ln - 1; i++) pos += lines[i].length + 1;
    pos += Math.max(0, (col || 1) - 1);
    editor.focus();
    editor.setSelectionRange(pos, pos);
    const targetTop = Math.max(0, (ln - 1) * LINE_H - editor.clientHeight / 2);
    editor.scrollTop = targetTop;
    syncScroll(); updateCursor();
    editor.setSelectionRange(pos, pos);
  }

  function insertText(text, from, to) {
    editor.focus();
    editor.setRangeText(text, from, to, 'end');
    tab().dirty = true;
    refreshEditor();
  }

  /* ---------------- autocomplete ---------------- */

  const ac = $('ac');
  function acMeasureFont() {
    const cs = getComputedStyle(editor);
    return cs.font && cs.font !== 'normal' ? cs.font : (cs.fontSize + ' ' + cs.fontFamily);
  }
  function openAC() {
    const { line, col, before } = caretLineCol();
    const caret = editor.selectionStart;
    const m = before.match(/([\w\u3400-\u9fff]*)$/);
    const prefix = m ? m[1] : '';
    S.acFrom = caret - prefix.length; S.acTo = caret;
    const t = tab();
    const items = WEI.completions(prefix, t.std, editor.value);
    if (!items.length) { closeAC(); return; }
    S.acItems = items; S.acIndex = 0;
    const cv = document.createElement('canvas');
    const ctx = cv.getContext('2d'); ctx.font = acMeasureFont();
    const width = ctx.measureText(before).width;
    const left = Math.max(6, Math.min($('codeWrap').clientWidth - 350, width + PAD_L - editor.scrollLeft));
    const below = (line * LINE_H + PAD_T - editor.scrollTop + 4);
    const top = below + 250 > $('codeWrap').clientHeight ? Math.max(4, below - 270) : below;
    ac.style.left = left + 'px'; ac.style.top = top + 'px';
    renderAC(); ac.hidden = false;
  }
  function renderAC() {
    ac.innerHTML = S.acItems.map((it, i) =>
      '<div class="ac-item' + (i === S.acIndex ? ' sel' : '') + '" data-i="' + i + '">' +
      '<span class="k">' + (it.kind === 'snippet' ? '◇' : it.kind === 'builtin' ? 'ƒ' : it.kind === 'ident' ? 'v' : 'K') + '</span>' +
      '<span class="l">' + esc(it.label) + '</span><span class="d">' + esc(it.detail) + '</span></div>').join('');
    const sel = ac.querySelector('.sel');
    if (sel) sel.scrollIntoView({ block: 'nearest' });
  }
  function closeAC() { ac.hidden = true; S.acItems = []; }
  function acApply() {
    const it = S.acItems[S.acIndex]; if (!it) return;
    insertText(it.insert, S.acFrom, S.acTo);
    closeAC();
  }
  function acMove(d) {
    if (ac.hidden || !S.acItems.length) return;
    S.acIndex = (S.acIndex + d + S.acItems.length) % S.acItems.length;
    renderAC();
  }

  /* ---------------- editor key handling ---------------- */

  function selectedLineRange() {
    const s = editor.selectionStart, e = editor.selectionEnd;
    const val = editor.value;
    const start = val.lastIndexOf('\n', s - 1) + 1;
    let end = val.indexOf('\n', e);
    if (end < 0) end = val.length;
    return { start, end, s, e, text: val.slice(start, end) };
  }
  function indentSelection(outdent) {
    const r = selectedLineRange();
    const lines = r.text.split('\n');
    const changed = lines.map((l) => outdent ? l.replace(/^ {1,4}/, '') : '    ' + l).join('\n');
    const deltaFirst = changed.length - r.text.length;
    insertText(changed, r.start, r.end);
    editor.setSelectionRange(Math.max(r.start, r.s + (outdent ? -4 : 4)),
      Math.max(r.start, r.e + deltaFirst));
  }
  function toggleComment() {
    const r = selectedLineRange();
    const lines = r.text.split('\n');
    const allCommented = lines.every((l) => /^\s*\/\//.test(l) || !l.trim());
    const changed = lines.map((l) => allCommented ? l.replace(/^(\s*)\/\/\s?/, '$1') :
      l.replace(/^(\s*)/, '$1// ')).join('\n');
    insertText(changed, r.start, r.end);
  }

  editor.addEventListener('input', () => { const t = tab(); if (t) t.dirty = true; closeAC(); refreshEditor(); });
  editor.addEventListener('scroll', syncScroll);
  editor.addEventListener('click', () => { closeAC(); updateCursor(); });
  editor.addEventListener('keyup', (e) => {
    if (['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Home', 'End', 'PageUp', 'PageDown'].includes(e.key)) updateCursor();
  });
  editor.addEventListener('keydown', (e) => {
    const ctrl = e.ctrlKey || e.metaKey;
    if (handleGlobalKeys(e)) return;
    if (!ac.hidden) {
      if (e.key === 'ArrowDown') { e.preventDefault(); acMove(1); return; }
      if (e.key === 'ArrowUp') { e.preventDefault(); acMove(-1); return; }
      if (e.key === 'Enter' || e.key === 'Tab') { e.preventDefault(); acApply(); return; }
      if (e.key === 'Escape') { e.preventDefault(); closeAC(); return; }
    }
    if (e.key === 'Tab') { e.preventDefault(); indentSelection(e.shiftKey); return; }
    if (ctrl && e.key === '/') { e.preventDefault(); toggleComment(); return; }
    if (ctrl && e.key === ' ') { e.preventDefault(); openAC(); return; }
    if (e.key === 'Enter') {
      const { before } = caretLineCol();
      const indent = (before.match(/^\s*/) || [''])[0] + (/\{\s*$/.test(before) ? '    ' : '');
      if (indent) { e.preventDefault(); insertText('\n' + indent, editor.selectionStart, editor.selectionEnd); }
      return;
    }
    // Typing a closer over an auto-inserted one just moves past it.
    if ([')', ']', '}', '"', "'"].includes(e.key) && editor.selectionStart === editor.selectionEnd) {
      const p = editor.selectionStart;
      if (editor.value[p] === e.key) {
        e.preventDefault();
        editor.setSelectionRange(p + 1, p + 1);
        updateCursor();
        return;
      }
    }
    const pairs = { '(': ')', '[': ']', '{': '}', '"': '"', "'": "'" };
    if (pairs[e.key] && !ctrl && !e.altKey) {
      const s = editor.selectionStart, en = editor.selectionEnd;
      const sel = editor.value.slice(s, en);
      if (sel || e.key === '"' || e.key === "'" || e.key === '(' || e.key === '[' || e.key === '{') {
        e.preventDefault();
        editor.setRangeText(e.key + sel + pairs[e.key], s, en, 'end');
        editor.setSelectionRange(s + 1 + sel.length, s + 1 + sel.length);
        tab().dirty = true; refreshEditor();
        return;
      }
    }
  });
  ac.addEventListener('mousedown', (e) => {
    const item = e.target.closest('.ac-item');
    if (!item) return;
    e.preventDefault();
    S.acIndex = Number(item.dataset.i);
    acApply();
  });

  /* ---------------- global shortcuts ---------------- */

  function handleGlobalKeys(e) {
    const ctrl = e.ctrlKey || e.metaKey;
    if (e.key === 'F5') { e.preventDefault(); doBuild(e.ctrlKey ? 'runonly' : 'run'); return true; }
    if (!ctrl) return false;
    const k = e.key.toLowerCase();
    if (k === 's') { e.preventDefault(); saveTab(); return true; }
    if (k === 'b') { e.preventDefault(); doBuild('build'); return true; }
    if (k === 'f') { e.preventDefault(); showFind(); return true; }
    if (k === 'n') { e.preventDefault(); showNew(); return true; }
    if (k === 'o') { e.preventDefault(); showOpen(); return true; }
    if (k === '/') { return false; } // handled after focus check
    return false;
  }
  document.addEventListener('keydown', (e) => {
    if (e.target === editor) return;
    if (handleGlobalKeys(e)) return;
    if (e.key === 'Escape') {
      document.querySelectorAll('.overlay').forEach((o) => { o.hidden = true; });
      $('findbar').hidden = true;
    }
  });

  /* ---------------- find ---------------- */

  function showFind() {
    $('findbar').hidden = false;
    $('findInput').focus();
    $('findInput').select();
  }
  function findAll() {
    const q = $('findInput').value;
    const code = editor.value;
    S.findHits = [];
    if (!q) { $('findCount').textContent = ''; return; }
    let i = 0;
    while ((i = code.indexOf(q, i)) >= 0) { S.findHits.push(i); i += q.length || 1; }
    S.findIndex = -1;
    $('findCount').textContent = S.findHits.length ? '0 / ' + S.findHits.length : '无结果';
  }
  function findMove(d) {
    if (!S.findHits.length) findAll();
    if (!S.findHits.length) return;
    S.findIndex = (S.findIndex + d + S.findHits.length) % S.findHits.length;
    const pos = S.findHits[S.findIndex];
    editor.focus(); editor.setSelectionRange(pos, pos + $('findInput').value.length);
    const line = editor.value.slice(0, pos).split('\n').length;
    editor.scrollTop = Math.max(0, (line - 1) * LINE_H - editor.clientHeight / 2);
    syncScroll(); updateCursor();
    $('findCount').textContent = (S.findIndex + 1) + ' / ' + S.findHits.length;
  }

  /* ---------------- dialect / options ---------------- */

  function syncDialectUI() {
    const t = tab(); if (!t) return;
    [...$('dialectSeg').children].forEach((b) => b.classList.toggle('active', b.dataset.std === t.std));
    const names = { wei27: 'Wei 27', zh: '中文', wenyan: '文言' };
    $('stStd').textContent = '方言 ' + names[t.std];
  }
  function buildFlags() {
    const flags = S.options.flags.slice();
    if (S.options.check) flags.push(S.options.check);
    return flags;
  }

  /* ---------------- side panels ---------------- */

  function activateSide(name) {
    [...document.querySelectorAll('.side-tabs button')].forEach((b) => b.classList.toggle('active', b.dataset.panel === name));
    ['files', 'examples', 'outline'].forEach((n) => $('panel-' + n).classList.toggle('active', n === name));
  }
  function renderFiles() {
    const box = $('fileTree');
    if (!S.files.length) {
      box.innerHTML = '<div class="tree-empty">工作区还没有 .wei 文件。<br>用「＋ 新建」或按 Ctrl+S 保存当前文件。</div>';
      return;
    }
    box.innerHTML = '<div class="tree-group">ide/workspace</div>' + S.files.map((f) =>
      '<button class="tree-item" data-file="' + esc(f.name) + '"><span class="ico">◆</span>' +
      '<span class="nm">' + esc(f.name) + '</span><span class="ln">' + Math.round(f.size / 100) / 10 + 'k</span></button>').join('');
    [...box.querySelectorAll('[data-file]')].forEach((b) => b.onclick = () => openWorkspaceFile(b.dataset.file));
  }
  function renderExamples() {
    const q = S.exampleFilter.toLowerCase();
    const list = S.examples.filter((e) => !q || e.file.toLowerCase().includes(q) || e.std.includes(q));
    const groups = [
      { key: 'wei27', label: 'Wei 27 · 标准方言' },
      { key: 'zh', label: '中文方言' },
      { key: 'wenyan', label: '文言方言' },
    ];
    let html = '';
    for (const g of groups) {
      const items = list.filter((e) => e.std === g.key);
      if (!items.length) continue;
      html += '<div class="tree-group">' + g.label + ' · ' + items.length + '</div>';
      html += items.map((e) =>
        '<button class="tree-item" data-ex="' + esc(e.file) + '"><span class="ico">' +
        (e.hasExpected ? '✓' : '◇') + '</span><span class="nm">' + esc(e.file) + '</span>' +
        (e.std !== 'wei27' ? '<span class="tag">' + e.std + '</span>' : '') + '</button>').join('');
    }
    $('exampleTree').innerHTML = html || '<div class="tree-empty">没有匹配的示例。</div>';
    [...$('exampleTree').querySelectorAll('[data-ex]')].forEach((b) => b.onclick = () => openExample(b.dataset.ex));
  }
  function renderOutline() {
    const t = tab(); if (!t) return;
    const items = WEI.outline(editor.value);
    $('outlineTree').innerHTML = items.length ? '<div class="tree-group">符号 · ' + items.length + '</div>' +
      items.map((o) => '<button class="tree-item" data-ol="' + o.line + '"><span class="ico">' +
        (o.kind === 'part' ? '▣' : 'ƒ') + '</span><span class="nm">' + esc(o.name) +
        '</span><span class="ln">' + o.line + '</span></button>').join('')
      : '<div class="tree-empty">未发现模块 / 函数声明。<br>形如 <code>create.mod Main::main()</code>。</div>';
    [...$('outlineTree').querySelectorAll('[data-ol]')].forEach((b) => b.onclick = () => jumpTo(Number(b.dataset.ol), 1));
  }
  function showExampleCard(t) {
    const card = $('exampleCard');
    if (!t || t.expected == null) { card.hidden = true; return; }
    card.hidden = false;
    $('ecTitle').textContent = t.name;
    $('ecStd').textContent = { wei27: 'wei27', zh: 'zh（中文）', wenyan: 'wenyan（文言）' }[t.std];
    $('ecExit').textContent = t.exit;
    $('ecExpected').textContent = String(t.expected);
  }

  async function openWorkspaceFile(name) {
    try {
      const r = await api('/api/read?scope=workspace&path=' + encodeURIComponent(name));
      openTab({ name, scope: 'workspace', content: r.text, std: guessStd(name, r.text),
        expected: null, exit: 0, stdin: '' });
      activateSide('files');
    } catch (e) { toast('打开失败：' + e.message, 'bad'); }
  }
  async function openExample(name) {
    const meta = S.examples.find((e) => e.file === name) || {};
    try {
      const r = await api('/api/read?scope=example&path=' + encodeURIComponent(name));
      openTab({ name, scope: 'example', content: r.text, std: meta.std || 'wei27',
        expected: meta.hasExpected ? meta.expected : null, exit: meta.exit || 0, stdin: meta.stdin || '' });
      $('stdinInput').value = meta.stdin || '';
      activateSide('examples');
      toast('已打开示例 ' + name + (meta.std !== 'wei27' ? '（方言 ' + meta.std + '）' : ''), 'ok');
    } catch (e) { toast('打开失败：' + e.message, 'bad'); }
  }
  function guessStd(name, text) {
    if (/^zh_/.test(name) || /创建\.|输出\s/.test(text)) return 'zh';
    if (/^wy_/.test(name) || /吾有|書之/.test(text)) return 'wenyan';
    return 'wei27';
  }

  /* ---------------- dialogs ---------------- */

  let pickedSnippet = 0;
  function showNew() {
    pickedSnippet = 0;
    $('snippetGrid').innerHTML = WEI.SNIPPETS.map((s, i) =>
      '<button class="snippet' + (i === 0 ? ' active' : '') + '" data-sn="' + i + '"><b>' +
      esc(s.label) + '</b><span>' + esc(s.detail) + '</span></button>').join('');
    [...$('snippetGrid').querySelectorAll('[data-sn]')].forEach((b) => b.onclick = () => {
      pickedSnippet = Number(b.dataset.sn);
      [...$('snippetGrid').children].forEach((c) => c.classList.toggle('active', c === b));
    });
    $('newName').value = 'untitled.wei';
    $('newModal').hidden = false; $('newName').focus(); $('newName').select();
  }
  async function createFile() {
    let name = $('newName').value.trim();
    if (!/\.wei$/i.test(name)) name += '.wei';
    if (!/^[\w\u4e00-\u9fff][\w\u4e00-\u9fff.\- ]*\.wei$/i.test(name) || name.includes('..')) {
      toast('文件名不合法，只允许工作区内的 .wei 文件名', 'bad'); return;
    }
    const sn = WEI.SNIPPETS[pickedSnippet];
    openTab({ name, scope: 'workspace', content: sn.text, std: sn.dialect, expected: null, exit: 0, stdin: '' });
    $('newModal').hidden = true;
    await saveTab(true);
    toast('已创建 ' + name, 'ok');
  }
  function showOpen() {
    const rows = [];
    rows.push('<div class="tree-group">工作区</div>');
    rows.push(...S.files.map((f) => '<button class="tree-item" data-of="' + esc(f.name) +
      '"><span class="ico">◆</span><span class="nm">' + esc(f.name) + '</span></button>'));
    rows.push('<div class="tree-group">示例库</div>');
    rows.push(...S.examples.map((e) => '<button class="tree-item" data-oe="' + esc(e.file) +
      '"><span class="ico">◇</span><span class="nm">' + esc(e.file) + '</span><span class="tag">' + esc(e.std) + '</span></button>'));
    $('openList').innerHTML = rows.join('') || '<div class="tree-empty">暂无文件</div>';
    [...$('openList').querySelectorAll('[data-of]')].forEach((b) => b.onclick = () => { $('openModal').hidden = true; openWorkspaceFile(b.dataset.of); });
    [...$('openList').querySelectorAll('[data-oe]')].forEach((b) => b.onclick = () => { $('openModal').hidden = true; openExample(b.dataset.oe); });
    $('openModal').hidden = false;
  }
  function showOptions() {
    $('optTarget').value = S.options.target;
    $('optCheck').value = S.options.check;
    [...document.querySelectorAll('#optionsModal [data-flag]')].forEach((c) =>
      c.checked = S.options.flags.includes(c.dataset.flag));
    $('optionsModal').hidden = false;
  }

  /* ---------------- save / build / run ---------------- */

  async function saveTab(silent) {
    const t = tab(); if (!t) return;
    t.content = editor.value;
    let name = t.name;
    if (!/\.wei$/i.test(name)) name += '.wei';
    try {
      const r = await api('/api/save', { method: 'POST', headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ filename: name, content: t.content }) });
      t.name = r.filename; t.scope = 'workspace'; t.dirty = false;
      S.files = r.files;
      renderFiles(); renderTabs(); refreshEditor(); showExampleCard(tab()); saveState();
      if (!silent) toast('已保存 ' + r.filename, 'ok');
    } catch (e) { toast('保存失败：' + e.message, 'bad'); }
  }

  function activatePane(name) {
    [...document.querySelectorAll('.bottom-tabs button[data-pane]')].forEach((b) =>
      b.classList.toggle('active', b.dataset.pane === name));
    document.querySelectorAll('.pane').forEach((p) => p.classList.toggle('active', p.id === 'pane-' + name));
    if ($('bottom').classList.contains('collapsed')) $('bottom').classList.remove('collapsed');
  }

  async function doBuild(mode) {
    if (S.busy) return;
    const t = tab(); if (!t) return;
    t.content = editor.value;
    let expected = undefined, expectedExit = undefined;
    if (mode === 'verify') {
      if (t.expected == null) {
        toast('当前文件不是示例清单里的程序，无法自动校验', 'bad');
        activatePane('help'); return;
      }
      expected = t.expected; expectedExit = t.exit;
    }
    const payload = {
      filename: /\.wei$/i.test(t.name) ? t.name : t.name + '.wei',
      code: t.content, std: t.std, flags: buildFlags(), target: S.options.target,
      mode: mode === 'verify' ? 'verify' : mode,
      stdin: $('stdinInput').value || t.stdin || '',
      expected, expectedExit,
    };
    S.busy = true;
    setStatus(mode === 'runonly' ? '运行中…' : '编译中…', 'busy');
    [...document.querySelectorAll('.tbtn')].forEach((b) => { if (b.id.startsWith('btn')) b.disabled = true; });
    try {
      const r = await api('/api/build', { method: 'POST', headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload) });
      applyResult(r, mode);
    } catch (e) {
      $('buildLog').textContent = '请求失败：' + e.message;
      activatePane('build');
      setStatus('请求失败', 'bad');
      toast('编译请求失败：' + e.message, 'bad');
    } finally {
      S.busy = false;
      [...document.querySelectorAll('.tbtn')].forEach((b) => b.disabled = false);
    }
  }

  function applyResult(r, mode) {
    S.lastResult = r;
    $('cmdLine').textContent = r.command || '';
    const log = [];
    if (r.stdout) log.push('── stdout ──\n' + r.stdout);
    if (r.stderr) log.push('── stderr / 诊断 ──\n' + r.stderr);
    if (!log.length) log.push(/^（/.test(r.command || '') ? r.command : '（编译器没有输出）');
    if (!/^（/.test(r.command || '')) {
      log.push('\n退出码 ' + r.exitCode + ' · 耗时 ' + r.buildMs + ' ms' +
        (r.timedOut ? ' · 编译超时' : ''));
    }
    $('buildLog').textContent = log.join('\n\n');
    $('normCode').textContent = r.normalized || '（本次未生成规范化源码）';

    let diags = r.diagnostics || [];
    if (!r.ok && !diags.length && (r.stderr || r.stdout)) {
      diags = [{ severity: 'error', code: '', message: '编译失败', file: '', line: 0, col: 0,
        help: [], raw: (r.stderr || r.stdout).trim(), stage: '', prediction: '', next: '' }];
    }
    S.diagnostics = diags;
    renderProblems(diags);
    refreshEditor();

    const run = r.run;
    if (run) {
      let out = run.stdout || '';
      if (run.stderr) out += (out && !out.endsWith('\n') ? '\n' : '') + '── stderr ──\n' + run.stderr;
      if (run.timedOut) out += '\n[运行超时，已终止进程]';
      $('runOutput').textContent = out || '（程序没有输出）';
      const meta = [];
      meta.push(r.ok ? '编译成功' : '编译失败');
      meta.push('编译 ' + r.buildMs + ' ms');
      meta.push('运行 ' + run.ms + ' ms');
      meta.push('退出码 ' + run.exitCode);
      if (run.match != null) meta.push(run.match ? '✓ 校验通过' : '✗ 与预期输出不符');
      $('runMeta').textContent = meta.join('   ·   ');
      $('dotOutput').hidden = false;
      $('dotOutput').style.background = run.match === false ? 'var(--red)' : 'var(--green)';
      if (run.match === false) {
        $('runOutput').textContent += '\n\n── 预期输出 ──\n' + run.expected;
      }
    } else if (r.ok) {
      $('runOutput').textContent = '（本次只编译，未运行）';
      $('runMeta').textContent = '编译成功 · ' + r.buildMs + ' ms · 可执行文件 ' + (r.exePath || '').split(/[\\/]/).pop();
    } else {
      $('runOutput').textContent = '编译未通过，没有可运行的程序。';
      $('runMeta').textContent = '编译失败 · 退出码 ' + r.exitCode;
    }

    if (!r.ok && diags.length) activatePane('problems');
    else if (run) activatePane('output');
    else activatePane('build');

    const runFailed = !!(run && run.stderr && /还没有可执行|无法在当前/.test(run.stderr));
    const ok = r.ok && !runFailed && (!run || run.match !== false);
    let label = ok ? '构建成功' : (run && run.match === false ? '校验未通过' : '构建失败');
    if (run && !ok && runFailed) label = '运行失败';
    if (ok && /^（/.test(r.command || '')) label = '运行完成';
    setStatus(label, ok ? '' : 'bad');
    let msg = ok ? '编译成功' : '编译失败，请查看诊断';
    if (run && run.match === true) msg = '示例校验通过 ✓';
    else if (run && run.match === false) msg = '输出与示例预期不符';
    else if (ok && /^（/.test(r.command || '')) msg = '运行完成';
    else if (!ok && runFailed) msg = run.stderr;
    toast(msg, ok ? 'ok' : 'bad');
  }

  function renderProblems(diags) {
    $('problemCount').textContent = diags.length;
    $('problemCount').classList.toggle('bad', diags.length > 0);
    if (!diags.length) {
      $('problems').innerHTML = '<div class="empty-note">✓ 没有诊断信息。<br>按 F5 编译并运行当前文件。</div>';
      return;
    }
    $('problems').innerHTML = diags.map((d, i) =>
      '<div class="prob' + (d.severity === 'warning' ? ' warn' : '') + '" data-p="' + i + '">' +
      '<span class="pi">' + (d.severity === 'warning' ? '⚠' : '✖') + '</span>' +
      '<div class="pb"><div class="pt">' + esc(d.message) + '</div>' +
      '<div class="pm">' + (d.file ? esc(d.file.split(/[\\/]/).pop()) : '') +
      (d.line ? ':' + d.line + ':' + d.col : '') + '</div>' +
      (d.help.length ? '<div class="ph">help: ' + esc(d.help[0]) + '</div>' : '') +
      (d.stage ? '<div class="pm">阶段: ' + esc(d.stage) + '</div>' : '') +
      '</div>' + (d.code ? '<span class="pcode" data-code="' + esc(d.code) + '">' + esc(d.code) + '</span>' : '') +
      '</div>').join('');
    [...$('problems').querySelectorAll('[data-p]')].forEach((el) => el.onclick = (e) => {
      if (e.target.dataset.code) return;
      const d = diags[Number(el.dataset.p)];
      if (d.line) jumpTo(d.line, d.col || 1);
      else activatePane('build');
    });
    [...$('problems').querySelectorAll('[data-code]')].forEach((el) => el.onclick = (e) => {
      e.stopPropagation(); showExplain(el.dataset.code);
    });
  }

  /* ---------------- codes / pipeline / info ---------------- */

  function renderCodes() {
    const codes = (S.info && S.info.codes) || [];
    $('codesList').innerHTML = codes.map((c) =>
      '<button data-code="' + esc(c.code) + '"><span class="cc">' + esc(c.code) +
      '</span><span class="cz">' + esc(c.zh) + '</span></button>').join('') ||
      '<div class="tree-empty">编译器未提供错误码索引。</div>';
    [...$('codesList').querySelectorAll('[data-code]')].forEach((b) => b.onclick = () =>
      showExplain(b.dataset.code, b));
  }
  async function showExplain(code, btn) {
    activatePane('codes');
    [...$('codesList').querySelectorAll('button')].forEach((b) => b.classList.toggle('active', b === btn));
    $('explainText').textContent = '正在查询 mtg explain ' + code + ' …';
    try {
      const r = await api('/api/explain?code=' + encodeURIComponent(code));
      $('explainText').textContent = r.text;
    } catch (e) { $('explainText').textContent = '查询失败：' + e.message; }
  }
  async function loadInfo() {
    try {
      const info = await api('/api/info');
      S.info = info;
      const first = (info.version || '').split(/\r?\n/)[0] || 'MTG';
      $('compilerChip').textContent = info.hasCompiler ? first : '⚠ 未找到 mtg 编译器';
      $('compilerChip').title = info.version || '';
      $('stCompiler').textContent = info.hasCompiler ? first.split(' - ')[0] : 'MTG 不可用';
      $('pipelineText').textContent = info.pipeline || '（无法获取编译流程）';
      renderCodes();
      if (!info.hasCompiler) toast('未找到编译器，请在仓库根目录放置 mtg.exe', 'bad');
    } catch (e) {
      $('compilerChip').textContent = '服务不可用';
      toast('后端信息获取失败：' + e.message, 'bad');
    }
  }
  async function loadLists() {
    try {
      const [ex, fi] = await Promise.all([api('/api/examples'), api('/api/files')]);
      S.examples = ex.examples; S.files = fi.files;
      renderExamples(); renderFiles();
      if (!S.files.length) {
        const t = tab();
        if (t && t.name === 'hello.wei') {
          try {
            const r = await api('/api/save', { method: 'POST', headers: { 'Content-Type': 'application/json' },
              body: JSON.stringify({ filename: 'hello.wei', content: t.content }) });
            S.files = r.files; renderFiles();
          } catch (_) {}
        }
      }
    } catch (e) { toast('文件列表加载失败：' + e.message, 'bad'); }
  }

  /* ---------------- wiring ---------------- */

  function bindUI() {
    $('dialectSeg').onclick = (e) => {
      const b = e.target.closest('button[data-std]'); if (!b) return;
      const t = tab(); if (!t) return;
      t.std = b.dataset.std;
      syncDialectUI(); refreshEditor(); showExampleCard(t);
      toast('已切换方言：' + b.textContent.trim(), 'ok');
    };
    document.querySelectorAll('.side-tabs button').forEach((b) => b.onclick = () => activateSide(b.dataset.panel));
    document.querySelectorAll('.bottom-tabs button[data-pane]').forEach((b) => b.onclick = () => activatePane(b.dataset.pane));
    $('btnClear').onclick = () => {
      $('runOutput').textContent = ''; $('buildLog').textContent = '';
      $('runMeta').textContent = '输出已清空。'; $('cmdLine').textContent = '';
      S.diagnostics = []; renderProblems([]); refreshEditor();
    };
    $('btnCollapse').onclick = () => {
      $('bottom').classList.toggle('collapsed');
      $('btnCollapse').textContent = $('bottom').classList.contains('collapsed') ? '▴' : '▾';
    };
    $('btnHelp').onclick = () => activatePane('help');
    $('btnTheme').onclick = () => {
      S.theme = S.theme === 'light' ? 'dark' : 'light';
      document.documentElement.dataset.theme = S.theme; saveState();
      toast('已切换到' + (S.theme === 'light' ? '浅色' : '深色') + '主题');
    };
    $('compilerChip').onclick = () => {
      const txt = (S.info && S.info.version) || '';
      if (navigator.clipboard) {
        navigator.clipboard.writeText(txt).then(() => toast('编译器信息已复制', 'ok')).catch(() => {});
      }
    };
    $('btnNew').onclick = showNew;
    $('btnOpen').onclick = showOpen;
    $('btnSave').onclick = () => saveTab();
    $('btnRefresh').onclick = loadLists;
    $('btnOptions').onclick = showOptions;
    $('btnBuildRun').onclick = () => doBuild('run');
    $('btnBuild').onclick = () => doBuild('build');
    $('btnRun').onclick = () => doBuild('runonly');
    $('btnVerify').onclick = () => doBuild('verify');
    $('btnVerifyCard').onclick = () => doBuild('verify');
    $('btnCreate').onclick = createFile;
    $('exampleSearch').oninput = (e) => { S.exampleFilter = e.target.value; renderExamples(); };
    $('tabs').onclick = (e) => {
      const x = e.target.closest('[data-close-tab]');
      if (x) { e.stopPropagation(); closeTab(x.dataset.closeTab); return; }
      const t = e.target.closest('.tab');
      if (t && t.dataset.id !== S.active) {
        const old = tab(); if (old) old.content = editor.value;
        S.active = t.dataset.id;
        setEditor(tab().content); syncDialectUI(); renderTabs(); refreshEditor(); showExampleCard(tab()); saveState();
      }
    };
    $('optTarget').onchange = (e) => { S.options.target = e.target.value; saveState(); };
    $('optCheck').onchange = (e) => { S.options.check = e.target.value; saveState(); };
    document.querySelectorAll('#optionsModal [data-flag]').forEach((c) => c.onchange = () => {
      const on = [...document.querySelectorAll('#optionsModal [data-flag]:checked')].map((x) => x.dataset.flag);
      S.options.flags = on; saveState();
    });
    document.querySelectorAll('[data-close]').forEach((b) => b.onclick = () => {
      b.closest('.overlay').hidden = true;
    });
    document.querySelectorAll('.overlay').forEach((o) => o.addEventListener('mousedown', (e) => {
      if (e.target === o) o.hidden = true;
    }));
    $('findInput').oninput = findAll;
    $('findInput').onkeydown = (e) => {
      if (e.key === 'Enter') { e.preventDefault(); findMove(e.shiftKey ? -1 : 1); }
      if (e.key === 'Escape') $('findbar').hidden = true;
    };
    $('findNext').onclick = () => findMove(1);
    $('findPrev').onclick = () => findMove(-1);
    $('findClose').onclick = () => { $('findbar').hidden = true; };
    $('newName').onkeydown = (e) => { if (e.key === 'Enter') createFile(); };

    // drag to resize the bottom panel
    let dragging = false;
    $('hResizer').addEventListener('mousedown', (e) => {
      dragging = true; e.preventDefault();
      document.body.style.cursor = 'row-resize';
    });
    window.addEventListener('mousemove', (e) => {
      if (!dragging) return;
      const h = Math.max(90, Math.min(window.innerHeight - 240, window.innerHeight - e.clientY - 26));
      $('bottom').style.height = h + 'px';
      $('bottom').classList.remove('collapsed');
      $('btnCollapse').textContent = '▾';
    });
    window.addEventListener('mouseup', () => { dragging = false; document.body.style.cursor = ''; });
  }

  async function init() {
    loadState(); bindUI();
    setEditor(tab().content);
    syncDialectUI(); renderTabs(); refreshEditor(); showExampleCard(tab());
    await Promise.all([loadInfo(), loadLists()]);
    setStatus('就绪 · Wei Studio 已连接本机编译器');
  }
  init();
})();
