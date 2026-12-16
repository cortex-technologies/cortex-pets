import { spawn } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const version = process.versions.node.split('.').map((part) => Number(part));
if (version[0] < 22 || (version[0] === 22 && version[1] < 18)) {
  process.exit(77);
}

const modPath = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', 'mods', 'cortex-pets.ts');

async function runChild(mode) {
  const module = await import(pathToFileURL(process.env.MOD_PATH).href);
  const cortexPets = module.default;
  const handlers = new Map();
  const hooks = [];
  const cmd = {
    on(name, handler) {
      const list = handlers.get(name) || [];
      list.push(handler);
      handlers.set(name, list);
    },
    hooks(hook) {
      hooks.push(hook);
    },
  };
  cortexPets(cmd);

  function dispatch(name, event) {
    for (const handler of handlers.get(name) || []) {
      try {
        const result = handler(event);
        if (result && typeof result.then === 'function') result.catch(() => {});
      } catch (e) {}
    }
  }

  async function teardown() {
    const pending = [];
    for (const hook of hooks) {
      if (hook && typeof hook.onSessionEnd === 'function') {
        try {
          const result = hook.onSessionEnd({ reason: 'shutdown' });
          if (result && typeof result.then === 'function') pending.push(result.catch(() => {}));
        } catch (e) {}
      }
    }
    dispatch('session_shutdown', { type: 'session_shutdown' });
    await Promise.allSettled(pending);
  }

  dispatch('run_start', { sessionId: 'mod-session' });
  dispatch('model_request_start', { model: 'deepseek/deepseek-v4.1-flash' });
  const start = performance.now();
  dispatch('run_end', { result: { stopReason: 'end_turn', finalText: 'finished' } });
  await teardown();
  const elapsed = performance.now() - start;
  if (mode === 'noserver') {
    process.stdout.write(JSON.stringify({ elapsed }) + '\n');
  }
  process.exit(0);
}

function wait(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

async function waitUntil(predicate, timeout) {
  const deadline = Date.now() + timeout;
  while (Date.now() < deadline) {
    if (predicate()) return true;
    await wait(10);
  }
  return predicate();
}

async function runParent() {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'cortex-pets-mod-test-'));
  try {
    const runtime = path.join(temp, 'runtime');
    const socketDir = path.join(runtime, 'cortex-pets');
    fs.mkdirSync(socketDir, { recursive: true, mode: 0o700 });
    fs.chmodSync(runtime, 0o700);
    fs.chmodSync(socketDir, 0o700);
    const socketPath = path.join(socketDir, 'socket');
    const lines = [];
    const server = net.createServer((connection) => {
      connection.setEncoding('utf8');
      let buffer = '';
      connection.on('data', (chunk) => {
        buffer += chunk;
        while (buffer.includes('\n')) {
          const newline = buffer.indexOf('\n');
          const line = buffer.slice(0, newline);
          buffer = buffer.slice(newline + 1);
          if (line) lines.push(JSON.parse(line));
        }
      });
    });
    await new Promise((resolve, reject) => {
      server.once('error', reject);
      server.listen(socketPath, resolve);
    });
    const child = spawn(process.execPath, [fileURLToPath(import.meta.url), 'child', 'server'], {
      env: { ...process.env, XDG_RUNTIME_DIR: runtime, MOD_PATH: modPath },
      stdio: ['ignore', 'pipe', 'pipe'],
    });
    let childError = '';
    child.stderr.on('data', (chunk) => {
      childError += chunk;
    });
    const code = await new Promise((resolve, reject) => {
      child.once('error', reject);
      child.once('close', resolve);
    });
    if (code !== 0) throw new Error('child exited ' + code + ': ' + childError);
    const arrived = await waitUntil(
      () => lines.some((line) => line.event === 'run_end') && lines.some((line) => line.event === 'session_end'),
      2000,
    );
    if (!arrived) throw new Error('missing events: ' + JSON.stringify(lines));
    await new Promise((resolve) => server.close(resolve));

    const emptyRuntime = path.join(temp, 'empty-runtime');
    fs.mkdirSync(emptyRuntime, { recursive: true, mode: 0o700 });
    fs.chmodSync(emptyRuntime, 0o700);
    const quick = spawn(process.execPath, [fileURLToPath(import.meta.url), 'child', 'noserver'], {
      env: { ...process.env, XDG_RUNTIME_DIR: emptyRuntime, MOD_PATH: modPath },
      stdio: ['ignore', 'pipe', 'pipe'],
    });
    let quickOut = '';
    let quickErr = '';
    quick.stdout.on('data', (chunk) => {
      quickOut += chunk;
    });
    quick.stderr.on('data', (chunk) => {
      quickErr += chunk;
    });
    const quickCode = await new Promise((resolve, reject) => {
      quick.once('error', reject);
      quick.once('close', resolve);
    });
    if (quickCode !== 0) throw new Error('quick child exited ' + quickCode + ': ' + quickErr);
    const measured = JSON.parse(quickOut.trim().split('\n').pop());
    if (!(measured.elapsed < 20)) throw new Error('no-server teardown took ' + measured.elapsed + ' ms');
  } finally {
    fs.rmSync(temp, { recursive: true, force: true });
  }
}

if (process.argv[2] === 'child') {
  runChild(process.argv[3]).catch((error) => {
    process.stderr.write(String(error && error.stack ? error.stack : error) + '\n');
    process.exit(1);
  });
} else {
  runParent().catch((error) => {
    process.stderr.write(String(error && error.stack ? error.stack : error) + '\n');
    process.exit(1);
  });
}
