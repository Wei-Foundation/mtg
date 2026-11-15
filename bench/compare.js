#!/usr/bin/env node
'use strict';

/*
 * MTG vs rustc 对照实验。
 *
 *   node bench/compare.js [--iterations 30] [--quick]
 *
 * 纪律（见 BEYOND-RUST.md §5）：
 *   - 每次编译前删除输出文件，避免任何缓存/跳过。
 *   - 两种编译器交替测量，抵消机器负载漂移。
 *   - 记录每次原始耗时，输出中位数 + p95 + 完整数组。
 *   - 自动比对两侧 stdout，语义不等价时该用例判为不可比，绝不排除不利数据。
 *   - rustc 用 -O（对应 MTG 默认开启优化），flag 全文记入 JSON。
 */

const fs = require('fs');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const CASES_DIR = path.join(__dirname, 'cases');
const MTG = process.env.MTG_BIN || path.join(ROOT, 'mtg.exe');
const RUSTC = process.env.RUSTC_BIN || 'rustc';

function opt(name, def) {
  const i = process.argv.indexOf(name);
  return i >= 0 && process.argv[i + 1] ? process.argv[i + 1] : def;
}
const ITER = parseInt(opt('--iterations', '30'), 10);
const QUICK = process.argv.includes('--quick');
const WARMUP = QUICK ? 1 : 3;
const N = QUICK ? 5 : ITER;

const WORK = fs.mkdtempSync(path.join(os.tmpdir(), 'mtg-bench-'));
const CASES = ['hello', 'sum', 'squares', 'result-chain'];

function run(cmd, args, extra) {
  return spawnSync(cmd, args, Object.assign({ encoding: 'utf8', windowsHide: true }, extra || {}));
}
function timed(cmd, args, out) {
  try { fs.rmSync(out, { force: true }); } catch (_) {}
  const t0 = process.hrtime.bigint();
  const r = run(cmd, args);
  const ms = Number(process.hrtime.bigint() - t0) / 1e6;
  return { ms, ok: r.status === 0, status: r.status, err: (r.stderr || '').slice(0, 300) };
}
function normalize(s) { return (s || '').replace(/\r\n/g, '\n').trimEnd(); }
function median(a) { const s = [...a].sort((x, y) => x - y); return s[Math.floor(s.length / 2)]; }
function p95(a) { const s = [...a].sort((x, y) => x - y); return s[Math.min(s.length - 1, Math.floor(s.length * 0.95))]; }
function round(x, n) { return Math.round(x * Math.pow(10, n)) / Math.pow(10, n); }
function sha(p) { return crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex'); }
function size(p) { try { return fs.statSync(p).size; } catch (_) { return 0; } }

function dirSize(dir) {
  let total = 0;
  const stack = [dir];
  while (stack.length) {
    const d = stack.pop();
    let ents;
    try { ents = fs.readdirSync(d, { withFileTypes: true }); } catch (_) { continue; }
    for (const e of ents) {
      const p = path.join(d, e.name);
      try {
        if (e.isDirectory()) stack.push(p);
        else if (e.isFile()) total += fs.statSync(p).size;
      } catch (_) {}
    }
  }
  return total;
}

function envFingerprint() {
  const rv = run(RUSTC, ['-Vv']);
  const mv = run(MTG, ['--version']);
  const sysroot = run(RUSTC, ['--print', 'sysroot']);
  return {
    platform: process.platform,
    arch: process.arch,
    cpu: (os.cpus()[0] || {}).model || 'unknown',
    cpus: os.cpus().length,
    totalmem_gb: round(os.totalmem() / 1024 ** 3, 1),
    node: process.version,
    rustc: normalize(rv.stdout).split('\n')[0] || 'N/A',
    rustc_full: normalize(rv.stdout),
    rustc_flags: '-O',
    rustc_sysroot: normalize(sysroot.stdout),
    mtg: normalize(mv.stdout).split('\n')[0] || 'N/A',
    mtg_flags: '(none; defaults: opt on, error-trace on)',
    mtg_binary_bytes: size(MTG),
    rustc_binary: (() => { try { return require('child_process').execFileSync('where', ['rustc'], { encoding: 'utf8' }).trim().split(/\r?\n/)[0]; } catch (_) { return 'N/A'; } })(),
    iterations: N,
    warmup: WARMUP,
    measured_at: new Date().toISOString(),
  };
}

function semanticCheck(weiExe, rsExe) {
  const a = run(weiExe, []);
  const b = run(rsExe, []);
  return {
    equal: normalize(a.stdout) === normalize(b.stdout),
    wei_out: normalize(a.stdout),
    rust_out: normalize(b.stdout),
    wei_exit: a.status,
    rust_exit: b.status,
  };
}

function reproducibility(build, outA, outB, name) {
  const a = build(outA), b = build(outB);
  return {
    target: name,
    ok: a.ok && b.ok,
    sha_a: a.ok ? sha(outA) : null,
    sha_b: b.ok ? sha(outB) : null,
    identical: a.ok && b.ok && sha(outA) === sha(outB),
  };
}

console.log('MTG vs rustc 对照实验');
console.log('  迭代', N, '次，warmup', WARMUP, '次，工作目录', WORK);
const env = envFingerprint();
console.log(' ', env.rustc, '|', env.mtg);

const results = [];
for (const c of CASES) {
  const weiSrc = path.join(CASES_DIR, c + '.wei');
  const rsSrc = path.join(CASES_DIR, c + '.rs');
  if (!fs.existsSync(weiSrc) || !fs.existsSync(rsSrc)) {
    console.log('  跳过', c, '(缺少用例文件)');
    continue;
  }
  const weiOut = path.join(WORK, c + '.exe');
  const rsOut = path.join(WORK, c + '-rs.exe');
  const weiArgs = ['build', weiSrc, '-o', weiOut];
  const rsArgs = ['-O', rsSrc, '-o', rsOut];

  for (let i = 0; i < WARMUP; i++) {
    timed(MTG, weiArgs, weiOut);
    timed(RUSTC, rsArgs, rsOut);
  }
  // 语义等价性：用最后一次成功构建的运行结果比对
  timed(MTG, weiArgs, weiOut);
  timed(RUSTC, rsArgs, rsOut);
  const sem = semanticCheck(weiOut, rsOut);

  const wei = [], rust = [];
  let failures = 0;
  for (let i = 0; i < N; i++) {
    const w = timed(MTG, weiArgs, weiOut);
    const r = timed(RUSTC, rsArgs, rsOut);
    if (!w.ok || !r.ok) { failures++; continue; }
    wei.push(w.ms);
    rust.push(r.ms);
  }
  const weiBytes = size(weiOut), rustBytes = size(rsOut);
  const row = {
    case: c,
    semantically_equal: sem.equal,
    wei_stdout: sem.wei_out,
    rust_stdout: sem.rust_out,
    failures,
    wei_ms_raw: wei.map(x => round(x, 3)),
    rust_ms_raw: rust.map(x => round(x, 3)),
    wei_median_ms: wei.length ? round(median(wei), 3) : null,
    rust_median_ms: rust.length ? round(median(rust), 3) : null,
    wei_p95_ms: wei.length ? round(p95(wei), 3) : null,
    rust_p95_ms: rust.length ? round(p95(rust), 3) : null,
    ratio_rust_over_wei: (wei.length && rust.length && median(wei) > 0)
      ? round(median(rust) / median(wei), 2) : null,
    wei_output_bytes: weiBytes,
    rust_output_bytes: rustBytes,
    size_ratio_rust_over_wei: weiBytes > 0 ? round(rustBytes / weiBytes, 2) : null,
  };
  results.push(row);
  console.log(' ', c.padEnd(14),
    'wei', String(row.wei_median_ms).padStart(9), 'ms',
    'rust', String(row.rust_median_ms).padStart(9), 'ms',
    'x' + row.ratio_rust_over_wei,
    sem.equal ? '输出一致' : '输出不一致(不可比)');
}

const repro = [
  reproducibility(o => timed(MTG, ['build', path.join(CASES_DIR, 'hello.wei'), '-o', o], o),
    path.join(WORK, 'r1.exe'), path.join(WORK, 'r2.exe'), 'MTG 生成物'),
  reproducibility(o => timed(RUSTC, ['-O', path.join(CASES_DIR, 'hello.rs'), '-o', o], o),
    path.join(WORK, 'r3.exe'), path.join(WORK, 'r4.exe'), 'rustc 生成物'),
];

const toolchain = {
  mtg_bytes: size(MTG),
  rustc_sysroot_bytes: env.rustc_sysroot ? dirSize(env.rustc_sysroot) : 0,
  note: 'Wei 侧只需单个可执行文件；Rust 侧统计 rustc --print sysroot 整个目录（含标准库 rlib）',
};
toolchain.ratio = toolchain.mtg_bytes > 0
  ? round(toolchain.rustc_sysroot_bytes / toolchain.mtg_bytes, 1) : null;

const out = {
  schema: 1,
  env,
  cases: results,
  reproducibility: repro,
  toolchain,
  qualitative: {
    D3_error_chain_deps: {
      wei: 0,
      rust: 2,
      note: 'Wei 编译期注入传播站点，零运行时依赖；Rust 看完整调用链通常需 anyhow + backtrace。人工判定，非自动测量。',
    },
    D4_fix_steps: { status: '待测', note: '需要人工协议，未自动测量' },
    D5_bootstrap_stages: { wei_planned: 3, wei_closed: false, rust_requires_llvm: true, note: 'Wei fixpoint 尚未打通，见 CHANGELOG Known Issues' },
  },
  discipline: '原始数组完整保留；语义不一致的用例标记 comparable=false 且不得从汇总中删除；未达标项原样保留。',
};

fs.writeFileSync(path.join(__dirname, 'RESULTS.json'), JSON.stringify(out, null, 2) + '\n');

const L = [];
L.push('# MTG vs rustc 对照实验', '');
L.push('> 由 `node bench/compare.js` 生成，勿手工编辑。数据纪律见 `BEYOND-RUST.md` §5。', '');
L.push('## 环境', '');
L.push('| 项 | 值 |', '| --- | --- |');
L.push('| 测量时间 | ' + env.measured_at + ' |');
L.push('| 平台 | ' + env.platform + ' ' + env.arch + ' / ' + env.cpu + ' / ' + env.cpus + ' 核 |');
L.push('| Node | ' + env.node + ' |');
L.push('| rustc | ' + env.rustc + ' |');
L.push('| rustc flags | `' + env.rustc_flags + '` |');
L.push('| MTG | ' + env.mtg + ' |');
L.push('| MTG flags | ' + env.mtg_flags + ' |');
L.push('| 迭代 / warmup | ' + env.iterations + ' / ' + env.warmup + ' |');
L.push('');
L.push('## D1 冷编译时间（毫秒，中位数）', '');
L.push('| 用例 | 输出一致 | Wei | rustc | rustc/Wei | Wei p95 | rustc p95 | 失败次数 |');
L.push('| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |');
for (const r of results) {
  L.push('| ' + r.case + ' | ' + (r.semantically_equal ? '是' : '否（不可比）') +
    ' | ' + r.wei_median_ms + ' | ' + r.rust_median_ms + ' | x' + r.ratio_rust_over_wei +
    ' | ' + r.wei_p95_ms + ' | ' + r.rust_p95_ms + ' | ' + r.failures + ' |');
}
L.push('');
L.push('完整原始数组见 `RESULTS.json` 的 `wei_ms_raw` / `rust_ms_raw`。', '');
L.push('## 生成物体积', '');
L.push('| 用例 | Wei (B) | rustc (B) | rustc/Wei |');
L.push('| --- | ---: | ---: | ---: |');
for (const r of results) L.push('| ' + r.case + ' | ' + r.wei_output_bytes + ' | ' + r.rust_output_bytes + ' | x' + r.size_ratio_rust_over_wei + ' |');
L.push('');
L.push('## D2 工具链体积', '');
L.push('| 项 | 字节 |');
L.push('| --- | ---: |');
L.push('| MTG 单文件 | ' + toolchain.mtg_bytes + ' |');
L.push('| rustc sysroot（含标准库） | ' + toolchain.rustc_sysroot_bytes + ' |');
L.push('| 比值 | x' + toolchain.ratio + ' |');
L.push('');
L.push('## D6 可复现构建', '');
L.push('| 目标 | 两次 SHA256 一致 |');
L.push('| --- | --- |');
for (const r of repro) L.push('| ' + r.target + ' | ' + (r.identical ? '是' : '否') + ' |');
L.push('');
L.push('## 定性项（非自动测量）', '');
L.push('- D3 错误链所需额外依赖：Wei 0；Rust 约 2（anyhow + backtrace），人工判定。');
L.push('- D4 诊断到修复的步数：待测。');
L.push('- D5 自举链：Wei 计划 3 阶段，**尚未闭环**（fixpoint 被保留字冲突阻塞）；Rust 自举需 LLVM。');
L.push('');
L.push('## 纪律', '');
L.push('- 每次编译前删除输出；两种编译器交替测量。');
L.push('- 语义不一致的用例标「不可比」并保留，不删除不利数据。');
L.push('- 未达标项原样留档，禁止下调指标。');
fs.writeFileSync(path.join(__dirname, 'RESULTS.md'), L.join('\n') + '\n');

console.log('');
console.log('结果已写入 bench/RESULTS.json 与 bench/RESULTS.md');
for (const r of repro) console.log('  可复现', r.target, r.identical ? '是' : '否');
console.log('  工具链', toolchain.mtg_bytes, 'B vs', toolchain.rustc_sysroot_bytes, 'B (x' + toolchain.ratio + ')');
try { fs.rmSync(WORK, { recursive: true, force: true }); } catch (_) {}
