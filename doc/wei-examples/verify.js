// Wei language example verifier.
// Reads manifest.json: [{file, std?, stdin?, expected, exit?}]
// Compiles each with mtg.exe, runs it, asserts stdout (trimmed trailing WS per line) and exit code.
const { execFileSync } = require('child_process');
const fs = require('fs');
const path = require('path');

const MTG = 'H:\\mtg\\mtg.exe';
const DIR = __dirname;
const manifest = JSON.parse(fs.readFileSync(path.join(DIR, 'manifest.json'), 'utf8'));

function norm(s) {
  return s.replace(/\r\n/g, '\n').replace(/\0/g, '').split('\n').map(l => l.replace(/\s+$/,'')).join('\n').replace(/\n+$/,'');
}

let pass = 0, fail = 0;
const failures = [];
for (const t of manifest) {
  const base = t.file.replace(/\.wei$/, '');
  const src = t.file;                 // relative: keeps error-trace paths stable
  const out = base + '.exe';
  const args = ['build', src, '-o', out];
  if (t.std) args.push('-std:' + t.std);
  let buildOk = true, buildLog = '';
  try {
    buildLog = execFileSync(MTG, args, { cwd: DIR, encoding: 'utf8', stdio: ['ignore','pipe','pipe'] });
  } catch (e) {
    buildOk = false;
    buildLog = (e.stdout || '') + (e.stderr || '') + (e.message || '');
  }
  if (!buildOk) {
    fail++; failures.push(`[BUILD FAIL] ${t.file}\n${norm(buildLog)}`);
    continue;
  }
  let runOut = '', runExit = 0;
  try {
    runOut = execFileSync(out, [], { cwd: DIR, encoding: 'utf8', input: t.stdin || '', stdio: ['pipe','pipe','pipe'], timeout: 15000 });
  } catch (e) {
    runOut = (e.stdout || '') + '';
    runExit = e.status == null ? -1 : e.status;
    if (e.stderr) runOut += ''; // keep stdout only for assertion
  }
  const gotOut = norm(runOut);
  const wantOut = norm(t.expected);
  const wantExit = t.exit == null ? 0 : t.exit;
  if (gotOut === wantOut && runExit === wantExit) {
    pass++;
    console.log(`PASS  ${t.file}${t.std ? ' ['+t.std+']' : ''}  (exit ${runExit})`);
  } else {
    fail++;
    failures.push(`[MISMATCH] ${t.file}${t.std ? ' ['+t.std+']' : ''}\n  expected exit=${wantExit} got=${runExit}\n  --- expected ---\n${wantOut}\n  --- got ---\n${gotOut}`);
    console.log(`FAIL  ${t.file}`);
  }
}
console.log(`\n==== ${pass} passed, ${fail} failed ====`);
if (failures.length) {
  console.log('\n' + failures.join('\n\n'));
  process.exit(1);
}