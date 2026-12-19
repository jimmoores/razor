#!/usr/bin/env node
/*
 *	run.mjs -- the tests of the Razor WebAssembly host
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node run.mjs [--cc COMPILER] [--build DIRECTORY] [--chrome PROGRAM]
 *	           [--python PROGRAM] [--list] [PATTERN]...
 *
 *	Builds tests/fake.c (a stand-in for a Razor program) for wasm32 and
 *	runs everything: the terminal's unit tests, the run-time core driven
 *	in this process, the launcher with pipes and files and on a
 *	pseudo-terminal, the packer and the development server, and packed
 *	pages in headless Chrome.  One line per test (PASS, FAIL or SKIP)
 *	and a summary; the exit status is 0 only when nothing failed.
 *
 *	    --cc COMPILER      the C compiler for wasm32-wasip1, with arguments
 *	                       if it needs any (default: $RAZOR_TEST_CC, else
 *	                       $WASI_SDK_PATH/bin/wasm32-wasip1-clang)
 *	    --build DIRECTORY  where the built files go (default: a new
 *	                       directory in the temporary directory, removed
 *	                       at the end)
 *	    --chrome PROGRAM   Chrome or Chromium for the browser tests (default:
 *	                       $CHROME, else the usual places); without one
 *	                       they are skipped
 *	    --python PROGRAM   python 3 for the pseudo-terminal tests (default:
 *	                       $PYTHON, else python3); without one they are
 *	                       skipped
 *	    --list             only name the tests
 *	    PATTERN            only the tests whose name contains a PATTERN
 *
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version.
 *
 *	This program is distributed in the hope that it will be useful,
 *	but WITHOUT ANY WARRANTY; without even the implied warranty of
 *	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *	GNU General Public License for more details.
 *
 *	You should have received a copy of the GNU General Public License
 *	along with this program; if not, write to the Free Software
 *	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { findChrome, launch } from './cdp.mjs';
import termTests from './test-term.mjs';
import coreTests from './test-core.mjs';
import nodeTests from './test-node.mjs';
import ptyTests from './test-pty.mjs';
import packTests from './test-pack.mjs';
import browserTests from './test-browser.mjs';

//{{{  constants
const TESTS = path.dirname(fileURLToPath(import.meta.url));
const HOST = path.dirname(TESTS);

const USAGE = 'usage: run.mjs [--cc COMPILER] [--build DIRECTORY] [--chrome PROGRAM] [--python PROGRAM] [--list] [PATTERN]...\n';

/* what a Razor module exports to its host: the linker is told, so that a missing one is an error */
const EXPORTS = ['razor_abi', 'razor_host_init', 'razor_run', 'razor_wake_delay_us', 'razor_event', 'razor_waiting'];

/* the ways tests/fake.c is built: name, and what is defined */
const VARIANTS = [
	['fake', []], ['fakeplug', ['-DFAKE_RAZOR_IMPORTS']], ['fakeabi', ['-DFAKE_ABI=99']], ['fakeenv', ['-DFAKE_FOREIGN_IMPORT']],
	['fakebig', ['-DFAKE_BULK_MIB=9']]
];

const TEST_TIMEOUT = 30000;
/* the most that is shown of the reason of a failure, in characters */
const DETAIL_MAX = 3000;
//}}}
//{{{  the command line
const options = { cc: null, build: null, chrome: null, python: null, list: false, patterns: [] };

for (let argv = process.argv.slice(2), i = 0; i < argv.length; i++) {
	const a = argv[i];
	const need = () => {
		if (++i >= argv.length) {
			process.stderr.write(`run: ${a} needs a value\n${USAGE}`);
			process.exit(64);
		}
		return argv[i];
	};

	if (a === '--cc') {
		options.cc = need();
	} else if (a === '--build') {
		options.build = need();
	} else if (a === '--chrome') {
		options.chrome = need();
	} else if (a === '--python') {
		options.python = need();
	} else if (a === '--list') {
		options.list = true;
	} else if (a === '--help' || a === '-h') {
		process.stdout.write(USAGE);
		process.exit(0);
	} else if (a.startsWith('-')) {
		process.stderr.write(`run: unknown option ${a}\n${USAGE}`);
		process.exit(64);
	} else {
		options.patterns.push(a);
	}
}
//}}}
//{{{  the tests
const tests = [];

/*
 * What a test file calls for each of its tests.  FN gets the context
 * and throws when the test fails; needs: 'python' or 'chrome' (the test
 * is skipped without it); timeout in milliseconds.
 */
const adder = (group) => (name, fn, opts = {}) => {
	tests.push({ name: `${group}: ${name}`, fn, needs: opts.needs || null, timeout: opts.timeout || TEST_TIMEOUT });
};

termTests(adder('terminal'));
coreTests(adder('core'));
nodeTests(adder('node'));
ptyTests(adder('pty'));
packTests(adder('pack'));
browserTests(adder('browser'));

const selected = tests.filter((t) => options.patterns.length === 0 || options.patterns.some((p) => t.name.includes(p)));

if (options.list) {
	for (const t of selected) {
		process.stdout.write(t.name + '\n');
	}
	process.exit(0);
}
//}}}
//{{{  what the tests need
const say = (line) => process.stdout.write(line + '\n');
const fatal = (text) => {
	say(`FAIL  ${text}`);
	say('razor wasmhost tests: not run');
	process.exit(1);
};

/* the compiler */
const ccText = options.cc || process.env.RAZOR_TEST_CC || (process.env.WASI_SDK_PATH ? path.join(process.env.WASI_SDK_PATH, 'bin', 'wasm32-wasip1-clang') : null);

if (ccText === null) {
	fatal('no compiler for the test program: say --cc COMPILER, or set RAZOR_TEST_CC or WASI_SDK_PATH');
}

const cc = fs.existsSync(ccText) ? [ccText] : ccText.split(/\s+/).filter((s) => s !== '');

/* the build directory */
const ownBuild = options.build === null;
const build = fs.realpathSync(ownBuild ? fs.mkdtempSync(path.join(os.tmpdir(), 'razor-wasmhost-tests-')) : (fs.mkdirSync(options.build, { recursive: true }), options.build));

/* python with a pseudo-terminal module, and Chrome */
const pythonName = options.python || process.env.PYTHON || 'python3';
const python = spawnSync(pythonName, ['-c', 'import pty, termios, select'], { stdio: 'ignore' }).status === 0 ? pythonName : null;
const chrome = typeof WebSocket === 'function' ? findChrome(options.chrome) : null;
const missing = {
	python: `no python 3 with a pty module (${pythonName})`,
	chrome: typeof WebSocket !== 'function' ? 'this node has no WebSocket (version 22 or later has)' : 'no Chrome found' + (options.chrome || process.env.CHROME ? ` at ${options.chrome || process.env.CHROME}` : ' (set CHROME, or say --chrome PROGRAM)')
};

/* the environment of everything that is started: nothing of the caller's that the host or the test program would act on */
const cleanEnv = Object.fromEntries(Object.entries(process.env).filter(([name]) => !/^(RAZOR_|FAKE_)/.test(name)));
const children = new Set();
let browser = null;

const ctx = {
	node: process.execPath,
	host: HOST,
	tests: TESTS,
	build,
	python,
	chrome,
	launcher: path.join(HOST, 'razor-node.mjs'),
	packer: path.join(HOST, 'razor-pack.mjs'),
	server: path.join(HOST, 'razor-serve.mjs'),
	plugin: path.join(TESTS, 'razor-plugin-test.js'),
	env: cleanEnv,
	/* the built modules: wasm.fake and so on */
	wasm: {},
	//{{{  start(command, args, opts)
	/*
	 * Starts a program and returns { child, out (), err (), waitOut
	 * (text), done }: done resolves with { status, signal, stdout,
	 * stderr, ms }.  opts: cwd, env (added to the clean one), input
	 * (written to its standard input, which is then closed unless
	 * keepStdin), stdin ('ignore', or a descriptor).
	 */
	start(command, args, opts = {}) {
		const started = Date.now();
		const child = spawn(command, args, {
			cwd: opts.cwd || build,
			env: { ...cleanEnv, ...opts.env },
			stdio: [opts.stdin === undefined ? 'pipe' : opts.stdin, 'pipe', 'pipe']
		});
		const out = [], err = [];
		const text = (list) => Buffer.concat(list).toString();

		children.add(child);
		child.stdout.on('data', (d) => out.push(d));
		child.stderr.on('data', (d) => err.push(d));
		if (child.stdin) {
			child.stdin.on('error', () => {});
			if (opts.input !== undefined) {
				child.stdin.write(opts.input);
			}
			if (!opts.keepStdin) {
				child.stdin.end();
			}
		}

		const done = new Promise((resolve) => {
			child.on('close', (status, signal) => {
				children.delete(child);
				resolve({ status, signal, stdout: text(out), stderr: text(err), ms: Date.now() - started });
			});
			child.on('error', (e) => {
				children.delete(child);
				resolve({ status: null, signal: null, stdout: text(out), stderr: `cannot start ${command}: ${e.message}`, ms: Date.now() - started });
			});
		});

		return {
			child,
			done,
			out: () => text(out),
			err: () => text(err),
			/* wait until the program has written TEXT to its standard output */
			async waitOut(wanted, timeout = 10000) {
				const end = Date.now() + timeout;

				while (!text(out).includes(wanted)) {
					if (Date.now() >= end || child.exitCode !== null || child.signalCode !== null) {
						throw new Error(`the program did not write ${JSON.stringify(wanted)}; it wrote ${JSON.stringify(text(out))} and, as errors, ${JSON.stringify(text(err))}`);
					}
					await new Promise((r) => setTimeout(r, 10));
				}
			}
		};
	},
	//}}}
	/* runs the launcher with ARGS to its end; opts as for start () */
	run(args, opts = {}) {
		return ctx.start(ctx.node, [ctx.launcher, ...args], opts).done;
	},
	/* the same for any of the host's node programs */
	runNode(script, args, opts = {}) {
		return ctx.start(ctx.node, [script, ...args], opts).done;
	},
	/* plays SCRIPT (see ptyrun.py) to the launcher with ARGS on a pseudo-terminal */
	async pty(script, args, opts = {}) {
		const r = await ctx.start(python, [path.join(TESTS, 'ptyrun.py'), JSON.stringify(script), ctx.node, ctx.launcher, ...args], opts).done;

		try {
			return JSON.parse(r.stdout);
		} catch (e) {
			throw new Error(`ptyrun.py failed: ${r.stderr || r.stdout}`);
		}
	},
	/* the one browser of the run */
	async browser() {
		if (browser === null) {
			browser = await launch({ chrome, profile: path.join(build, 'chrome-profile'), timeout: 20000 });
		}
		return browser;
	},
	/* a file name in the build directory */
	file: (...names) => path.join(build, ...names),
	fileUrl: (file, query = '') => pathToFileURL(file).href + query
};
//}}}
//{{{  build the test program
for (const [name, defines] of VARIANTS) {
	const out = path.join(build, name + '.wasm');
	const r = spawnSync(cc[0], [...cc.slice(1), '-O2', '-Wall', '-Werror', ...defines, '-o', out, path.join(TESTS, 'fake.c'), ...EXPORTS.map((e) => '-Wl,--export=' + e), '-Wl,-z,stack-size=1048576'], { encoding: 'utf8' });

	if (r.error || r.status !== 0) {
		if (ownBuild) {
			fs.rmSync(build, { recursive: true, force: true });
		}
		fatal(`cannot build ${name}.wasm with ${cc.join(' ')}: ${r.error ? r.error.message : r.stderr}`);
	}
	ctx.wasm[name] = out;
}
//}}}
//{{{  run
const count = { PASS: 0, FAIL: 0, SKIP: 0 };
const skippedFor = new Set();

for (const t of selected) {
	const started = Date.now();
	let timer = null, verdict = 'PASS', detail = '';

	if (t.needs !== null && ctx[t.needs] === null) {
		verdict = 'SKIP';
		detail = missing[t.needs];
		skippedFor.add(t.needs);
	} else {
		try {
			await Promise.race([
				t.fn(ctx),
				new Promise((resolve, reject) => {
					timer = setTimeout(() => reject(new Error(`no result after ${t.timeout / 1000} seconds`)), t.timeout);
				})
			]);
		} catch (e) {
			verdict = 'FAIL';
			detail = e && e.message ? e.message : String(e);
			if (detail.length > DETAIL_MAX) {
				detail = `${detail.slice(0, DETAIL_MAX)}\n... (${detail.length - DETAIL_MAX} more characters)`;
			}
		}
		clearTimeout(timer);
		/* nothing a test started outlives it */
		for (const child of children) {
			child.kill('SIGKILL');
		}
		children.clear();
	}
	count[verdict]++;
	say(`${verdict}  ${t.name}${verdict === 'PASS' ? ` (${Date.now() - started} ms)` : ': ' + detail.replace(/\n/g, '\n      ')}`);
}

if (browser !== null) {
	await browser.close();
}
fs.rmSync(path.join(build, 'chrome-profile'), { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
if (ownBuild) {
	fs.rmSync(build, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
}

say(`razor wasmhost tests: ${count.PASS} passed, ${count.FAIL} failed, ${count.SKIP} skipped`);
if (skippedFor.has('chrome')) {
	say(`razor wasmhost tests: the browser tests were SKIPPED: ${missing.chrome}`);
}
if (skippedFor.has('python')) {
	say(`razor wasmhost tests: the pseudo-terminal tests were SKIPPED: ${missing.python}`);
}
process.exit(count.FAIL === 0 ? 0 : 1);
//}}}
