'use strict';
/* Wei Studio - local IDE backend.
 * Zero dependencies: Node >= 18 built-ins only.
 * It exposes a small JSON API around the MTG compiler (mtg.exe) and serves the UI.
 */

const http = require('node:http');
const fs = require('node:fs');
const path = require('node:path');
const { spawn, spawnSync } = require('node:child_process');

const ROOT = path.resolve(__dirname, '..');
const PUBLIC = path.join(__dirname, 'public');
const WORKSPACE = path.join(__dirname, 'workspace');
const NORM_DIR = path.join(WORKSPACE, '.norm');
const EXAMPLES = path.join(ROOT, 'doc', 'wei-examples');
const IS_WIN = process.platform === 'win32';
const PORT = Number(process.env.WEI_IDE_PORT || 7788);
const MAX_BODY = 4 * 1024 * 1024;

for (const dir of [WORKSPACE, NORM_DIR]) {
  if (!fs.existsSync(dir)) fs.mkdirSync(dir, { recursive: true });
}

function findCompiler() {
  const candidates = [
    process.env.WEI_MTG,
    path.join(ROOT, 'mtg.exe'),
    path.join(ROOT, 'vendor', 'mtg.exe'),
    path.join(ROOT, 'mtg'),
  ].filter(Boolean);
  for (const p of candidates) {
    try { if (fs.existsSync(p) && fs.statSync(p).isFile()) return p; } catch (_) {}
  }
  return null;
}
const COMPILER = findCompiler();

/* ---------- small helpers ---------- */

function decode(buf) {
  if (!buf || !buf.length) return '';
  try {
    return new TextDecoder('utf-8', { fatal: true }).decode(buf);
  } catch (_) {
    try { return new TextDecoder('gbk').decode(buf); } catch (_) { return buf.toString('utf8'); }
  }
}

function runSync(args) {
  if (!COMPILER) return { ok: false, out: '', err: '未找到编译器' };
  try {
    const r = spawnSync(COMPILER, args, { encoding: null, windowsHide: true, timeout: 15000 });
    return { ok: r.status === 0, out: decode(r.stdout), err: decode(r.stderr), code: r.status };
  } catch (e) {
    return { ok: false, out: '', err: String(e.message || e) };
  }
}

function runChild(file, args, opts = {}) {
  return new Promise((resolve) => {
    let child;
    try {
      child = spawn(file, args, {
        cwd: opts.cwd || WORKSPACE,
        windowsHide: true,
        stdio: ['pipe', 'pipe', 'pipe'],
        env: { ...process.env, NO_COLOR: '1' },
      });
    } catch (e) {
      return resolve({ code: -1, stdout: '', stderr: String(e.message || e), timedOut: false });
    }
    const chunks = { out: [], err: [] };
    let size = 0;
    let done = false;
    let timedOut = false;
    const timer = setTimeout(() => {
      timedOut = true;
      try { child.kill('SIGKILL'); } catch (_) {}
    }, opts.timeout || 30000);

    const collect = (which) => (b) => {
      if (size > 2 * 1024 * 1024) return;
      size += b.length;
      chunks[which].push(b);
    };
    child.stdout.on('data', collect('out'));
    child.stderr.on('data', collect('err'));
    child.on('error', (e) => { chunks.err.push(Buffer.from(String(e.message || e))); });
    child.on('close', (code) => {
      if (done) return;
      done = true;
      clearTimeout(timer);
      resolve({
        code: code == null ? -1 : code,
        stdout: decode(Buffer.concat(chunks.out)),
        stderr: decode(Buffer.concat(chunks.err)),
        timedOut,
      });
    });
    try {
      child.stdin.end(opts.stdin ? String(opts.stdin) : '');
    } catch (_) {}
  });
}

function send(res, code, body, type = 'application/json; charset=utf-8') {
  const data = typeof body === 'string' || Buffer.isBuffer(body) ? body : JSON.stringify(body);
  res.writeHead(code, { 'Content-Type': type, 'Cache-Control': 'no-store' });
  res.end(data);
}
const json = (res, obj, code = 200) => send(res, code, JSON.stringify(obj));
const fail = (res, msg, code = 400) => json(res, { error: msg }, code);

function readBody(req) {
  return new Promise((resolve, reject) => {
    let buf = [];
    let len = 0;
    req.on('data', (c) => {
      len += c.length;
      if (len > MAX_BODY) { reject(new Error('请求体过大')); req.destroy(); return; }
      buf.push(c);
    });
    req.on('end', () => {
      try { resolve(buf.length ? JSON.parse(Buffer.concat(buf).toString('utf8')) : {}); }
      catch (e) { reject(new Error('JSON 解析失败: ' + e.message)); }
    });
    req.on('error', reject);
  });
}

// Only flat, safe .wei names are allowed in the workspace.
function safeName(name) {
  if (typeof name !== 'string') return null;
  const n = name.trim().replace(/\\/g, '/');
  if (!n || n.includes('/') || n.includes('..') || n.includes('\0')) return null;
  if (!/^[\w\u4e00-\u9fff][\w\u4e00-\u9fff.\- ]*\.wei$/i.test(n)) return null;
  return n;
}
function inside(base, target) {
  const rel = path.relative(base, target);
  return rel && !rel.startsWith('..') && !path.isAbsolute(rel);
}

function parseCodes(text) {
  const out = [];
  for (const line of String(text).split(/\r?\n/)) {
    const m = line.match(/^\s*(E\d{4})\s+(.+?)\s*$/);
    if (!m) continue;
    const parts = m[2].split(/\s{2,}/).filter(Boolean);
    out.push({ code: m[1], zh: parts[0] || '', en: parts.slice(1).join(' ') || '' });
  }
  return out;
}

// Turn the compiler's rich diagnostic block into clickable problem entries.
function parseDiagnostics(text) {
  const lines = String(text || '').split(/\r?\n/);
  const items = [];
  let cur = null;
  const head = /^\s*(error|warning|note)\s*(\[[^\]]+\])?\s*:\s*(.*)$/i;
  for (const line of lines) {
    const m = line.match(head);
    if (m) {
      cur = {
        severity: m[1].toLowerCase(),
        code: m[2] ? m[2].slice(1, -1) : '',
        message: m[3].trim(),
        file: '', line: 0, col: 0,
        help: [], stage: '', prediction: '', next: '',
        raw: [line],
      };
      items.push(cur);
      continue;
    }
    if (!cur) continue;
    cur.raw.push(line);
    const at = line.match(/-->\s*(.+?):(\d+):(\d+)/);
    if (at && !cur.line) {
      cur.file = at[1].trim();
      cur.line = Number(at[2]);
      cur.col = Number(at[3]);
    }
    const help = line.match(/^\s*=\s*help:\s*(.*)$/i);
    if (help) cur.help.push(help[1].trim());
    const stage = line.match(/^\s*=\s*阶段:\s*(.*)$/);
    if (stage) cur.stage = stage[1].trim();
    const pred = line.match(/^\s*=\s*预判:\s*(.*)$/);
    if (pred) cur.prediction = pred[1].trim();
    const next = line.match(/^\s*=\s*继续:\s*(.*)$/);
    if (next) cur.next = next[1].trim();
  }
  return items.map((d) => ({ ...d, raw: d.raw.join('\n').replace(/\n+$/, '') }));
}

function normalizeOutput(s) {
  return String(s || '').replace(/\r\n/g, '\n').replace(/\0/g, '')
    .split('\n').map((l) => l.replace(/\s+$/, '')).join('\n').replace(/\n+$/, '');
}

/* ---------- compiler facts, cached at boot ---------- */

const versionOut = COMPILER ? runSync(['--version']) : { out: '', err: '' };
const codesOut = COMPILER ? runSync(['--list-codes']) : { out: '', err: '' };
const pipelineOut = COMPILER ? runSync(['--pipeline']) : { out: '', err: '' };
const CODES = parseCodes(codesOut.out);
const PIPELINE = pipelineOut.out || '';
const VERSION = (versionOut.out || versionOut.err || '').split(/\r?\n/).slice(0, 6).join('\n').trim();

/* ---------- API ---------- */

function listWorkspace() {
  const files = [];
  const walk = (dir, rel) => {
    let entries = [];
    try { entries = fs.readdirSync(dir, { withFileTypes: true }); } catch (_) { return; }
    for (const e of entries) {
      if (e.name.startsWith('.')) continue;
      const full = path.join(dir, e.name);
      const r = rel ? rel + '/' + e.name : e.name;
      if (e.isDirectory()) { if (rel.split('/').length < 3) walk(full, r); continue; }
      if (!/\.wei$/i.test(e.name)) continue;
      let st;
      try { st = fs.statSync(full); } catch (_) { continue; }
      files.push({ name: r, size: st.size, mtime: st.mtimeMs });
    }
  };
  walk(WORKSPACE, '');
  return files.sort((a, b) => a.name.localeCompare(b.name));
}

function exampleList() {
  let manifest = [];
  try { manifest = JSON.parse(fs.readFileSync(path.join(EXAMPLES, 'manifest.json'), 'utf8')); } catch (_) {}
  let extra = [];
  try {
    extra = fs.readdirSync(EXAMPLES).filter((f) => /\.wei$/i.test(f) && !manifest.some((m) => m.file === f))
      .map((f) => ({ file: f }));
  } catch (_) {}
  return [...manifest, ...extra].map((m) => ({
    file: m.file,
    std: m.std || 'wei27',
    expected: m.expected || '',
    exit: m.exit == null ? 0 : m.exit,
    stdin: m.stdin || '',
    hasExpected: m.expected != null,
  }));
}

function readScoped(scope, rel) {
  if (typeof rel !== 'string' || rel.includes('\0') || rel.includes('..')) return null;
  const clean = rel.replace(/\\/g, '/').replace(/^\/+/, '');
  let base;
  if (scope === 'example') base = EXAMPLES;
  else if (scope === 'workspace') base = WORKSPACE;
  else if (scope === 'repo') base = ROOT;
  else return null;
  const full = path.resolve(base, clean);
  if (full !== path.resolve(base) && !inside(base, full)) return null;
  try {
    if (!fs.statSync(full).isFile()) return null;
    return fs.readFileSync(full, 'utf8');
  } catch (_) { return null; }
}

const STD_ALIAS = { wei27: '', zh: 'zh', chinese: 'zh', wenyan: 'wenyan', classical: 'wenyan' };

async function runExe(exePath, body) {
  const expected = body.expected != null ? normalizeOutput(body.expected) : null;
  const empty = { ok: false, stdout: '', stderr: '', exitCode: -1, ms: 0, timedOut: false,
    expected, expectedExit: body.expectedExit, match: null };
  if (body.target === 'linux64') {
    return { ...empty, stderr: 'linux64 目标生成的是 ELF 程序，无法在当前 Windows 环境直接运行。' };
  }
  if (!fs.existsSync(exePath)) {
    return { ...empty, stderr: '还没有可执行文件，请先按 F5 或点击「编译」。' };
  }
  const t1 = Date.now();
  const r = await runChild(exePath, [], { stdin: body.stdin || '', timeout: 12000, cwd: WORKSPACE });
  const run = {
    ok: r.code === 0 && !r.timedOut,
    stdout: r.stdout, stderr: r.stderr, exitCode: r.code,
    ms: Date.now() - t1, timedOut: r.timedOut,
    expected, expectedExit: body.expectedExit, match: null,
  };
  if (expected != null) {
    run.match = normalizeOutput(r.stdout) === expected &&
      r.code === (body.expectedExit == null ? 0 : Number(body.expectedExit));
  }
  return run;
}

async function handleBuild(body) {
  if (!COMPILER) throw new Error('未找到 mtg 编译器（请设置 WEI_MTG 或把 mtg.exe 放在仓库根目录）');
  const name = safeName(body.filename) || 'main.wei';
  const srcPath = path.join(WORKSPACE, name);
  const exeName = name.replace(/\.wei$/i, '') + (IS_WIN ? '.exe' : '');
  const exePath = path.join(WORKSPACE, exeName);
  const normPath = path.join(NORM_DIR, name + '.wei27.txt');
  const mode = body.mode || 'build';

  // "运行" only: reuse the previously produced executable.
  if (mode === 'runonly') {
    return {
      ok: true, command: '（仅运行已有程序，跳过编译）', stdout: '', stderr: '', exitCode: 0,
      buildMs: 0, timedOut: false, diagnostics: [], normalized: '', srcPath, exePath,
      run: await runExe(exePath, body),
    };
  }

  const code = typeof body.code === 'string' ? body.code : '';
  fs.writeFileSync(srcPath, code, 'utf8');

  const opts = Array.isArray(body.flags) ? body.flags.filter((f) => /^-[A-Za-z0-9:=._\-<>/]+$/.test(f)) : [];
  const std = STD_ALIAS[body.std] !== undefined ? STD_ALIAS[body.std] : '';
  const args = ['build', srcPath, '-o', exePath, '-no-color', '-emit-norm:' + normPath];
  if (std) args.push('-std:' + std);
  if (body.target === 'linux64' || body.target === 'win64') args.push('-target', body.target);
  args.push(...opts);

  const t0 = Date.now();
  const build = await runChild(COMPILER, args, { timeout: 60000 });
  const buildMs = Date.now() - t0;

  let normalized = '';
  try { normalized = fs.readFileSync(normPath, 'utf8'); } catch (_) {}
  const diagnostics = parseDiagnostics(build.stderr + '\n' + build.stdout);
  const result = {
    ok: build.code === 0,
    command: (path.basename(COMPILER) + ' ' + args.map((a) => (/\s/.test(a) ? '"' + a + '"' : a)).join(' '))
      .replace(/[A-Za-z]:[\\/][^\s"']+/g, (p) => path.basename(p)),
    stdout: build.stdout,
    stderr: build.stderr,
    exitCode: build.code,
    buildMs,
    timedOut: build.timedOut,
    diagnostics,
    normalized,
    srcPath,
    exePath,
    run: null,
  };

  if (result.ok && (mode === 'run' || mode === 'verify')) {
    result.run = await runExe(exePath, body);
  }
  return result;
}

/* ---------- HTTP server ---------- */

const MIME = {
  '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8', '.json': 'application/json; charset=utf-8',
  '.png': 'image/png', '.svg': 'image/svg+xml', '.ico': 'image/x-icon',
  '.woff2': 'font/woff2', '.map': 'application/json',
};

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://localhost');
  const p = url.pathname;

  try {
    if (p.startsWith('/api/')) {
      if (req.method === 'GET') {
        switch (p) {
          case '/api/info':
            return json(res, {
              ok: true, root: ROOT, workspace: WORKSPACE, compiler: COMPILER,
              hasCompiler: !!COMPILER, platform: process.platform, isWindows: IS_WIN,
              version: VERSION, codes: CODES, pipeline: PIPELINE,
              dialects: ['wei27', 'zh', 'wenyan'],
            });
          case '/api/version': return json(res, { text: VERSION });
          case '/api/pipeline': return json(res, { text: PIPELINE });
          case '/api/codes': return json(res, { codes: CODES });
          case '/api/files': return json(res, { files: listWorkspace() });
          case '/api/examples': return json(res, { examples: exampleList() });
          case '/api/read': {
            const text = readScoped(url.searchParams.get('scope'), url.searchParams.get('path'));
            return text == null ? fail(res, '文件不存在或越界', 404) : json(res, { text });
          }
          case '/api/explain': {
            const code = (url.searchParams.get('code') || '').trim();
            if (!/^E\d{4}$/.test(code)) return fail(res, '非法错误码');
            const r = runSync(['explain', code]);
            return json(res, { text: r.out || r.err, code });
          }
          default: return fail(res, '未知接口', 404);
        }
      }
      if (req.method === 'POST') {
        const body = await readBody(req);
        switch (p) {
          case '/api/save': {
            const name = safeName(body.filename);
            if (!name) return fail(res, '文件名不合法（只允许工作区内的 .wei 文件名）');
            if (typeof body.content !== 'string') return fail(res, '缺少内容');
            fs.writeFileSync(path.join(WORKSPACE, name), body.content, 'utf8');
            return json(res, { ok: true, filename: name, files: listWorkspace() });
          }
          case '/api/build': return json(res, await handleBuild(body));
          default: return fail(res, '未知接口', 404);
        }
      }
      return fail(res, '不支持的方法', 405);
    }

    // static assets
    let rel = p === '/' ? 'index.html' : decodeURIComponent(p.replace(/^\/+/, ''));
    if (p === '/wei.png') {
      try { return send(res, 200, fs.readFileSync(path.join(ROOT, 'Wei.png')), 'image/png'); }
      catch (_) { return fail(res, 'logo 不存在', 404); }
    }
    const file = path.resolve(PUBLIC, rel);
    if (file !== path.resolve(PUBLIC) && !inside(PUBLIC, file)) return fail(res, '越界', 403);
    try {
      const data = fs.readFileSync(file);
      return send(res, 200, data, MIME[path.extname(file).toLowerCase()] || 'application/octet-stream');
    } catch (_) { return fail(res, '资源不存在: ' + rel, 404); }
  } catch (e) {
    return fail(res, String(e && e.message || e), 500);
  }
});

server.listen(PORT, '127.0.0.1', () => {
  console.log('');
  console.log('  Wei Studio 已启动');
  console.log('  ─────────────────────────────────────────────');
  console.log('  地址     http://127.0.0.1:' + PORT);
  console.log('  编译器   ' + (COMPILER || '未找到！请检查 mtg.exe'));
  console.log('  工作区   ' + WORKSPACE);
  console.log('  示例库   ' + (fs.existsSync(EXAMPLES) ? EXAMPLES : '未找到'));
  console.log('');
});

server.on('error', (e) => {
  console.error('启动失败:', e.message);
  process.exit(1);
});

// Convenience: open the UI in the default browser on Windows (opt out with WEI_IDE_NO_OPEN=1).
if (IS_WIN && !process.env.WEI_IDE_NO_OPEN) {
  try {
    spawn('cmd', ['/c', 'start', '', 'http://127.0.0.1:' + PORT],
      { windowsHide: true, detached: true, stdio: 'ignore' }).unref();
  } catch (_) {}
}
