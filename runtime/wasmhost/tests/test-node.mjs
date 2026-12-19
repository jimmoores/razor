/*
 *	test-node.mjs -- tests of the launcher (razor-node.mjs) as a process:
 *	pipes, files, signals, exit statuses, plug-ins, the file system
 *	Copyright (C) 2026 The Razor developers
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

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { importPlugin } from '../razor-nodelib.mjs';

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/* the run R ended by itself with STATUS and wrote nothing but ERRORS to its standard error */
function ended(r, status = 0, errors = '') {
	assert.equal(r.signal, null, `ended by ${r.signal}`);
	assert.equal(r.status, status, `status ${r.status}, standard error: ${r.stderr}`);
	if (errors !== null) {
		assert.equal(r.stderr, errors);
	}
}

/* the number in an "elapsed N ms" line */
function elapsed(text) {
	const m = /elapsed (\d+) ms/.exec(text);

	assert.ok(m, `no elapsed time in ${JSON.stringify(text)}`);
	return Number(m[1]);
}

/*
 *	Sends SIGNAL to the program that ctx.start () started as P, and
 *	returns { r, ms }: its end, and the milliseconds from the signal to
 *	it.  A program that has not ended LIMIT milliseconds later is killed,
 *	and that is a failure.
 */
async function afterSignal(p, signal, limit = 5000) {
	const sent = Date.now();
	let timer, r;

	p.child.kill(signal);
	r = await Promise.race([p.done, new Promise((resolve) => {
		timer = setTimeout(resolve, limit, null);
	})]);
	clearTimeout(timer);
	if (r === null) {
		p.child.kill('SIGKILL');
		await p.done;
		assert.fail(`${signal} did not end the program in ${limit} ms`);
	}
	return { r, ms: Date.now() - sent };
}

/*
 *	MEASURE runs something and returns the milliseconds it took, having
 *	checked itself that it was not too fast: that must hold every time.
 *	Too slow can happen to anything once on a machine that is busy with
 *	other work, so being on time (at most MAX) is asked of one attempt
 *	in three.
 */
export async function notLate(max, measure) {
	let ms;

	for (let attempt = 0; attempt < 3; attempt++) {
		ms = await measure();
		if (ms <= max) {
			return;
		}
	}
	assert.fail(`${ms} ms where ${max} would have been on time, in each of three attempts`);
}

/*
 *	A copy of the host as it is installed: the files that FILES names,
 *	and nothing else, in a directory of their own.
 */
export function stage(ctx) {
	const dir = ctx.file('stage');

	if (!fs.existsSync(dir)) {
		fs.mkdirSync(dir);
		for (const name of fs.readFileSync(path.join(ctx.host, 'FILES'), 'utf8').split('\n')) {
			if (name.trim() !== '' && !name.startsWith('#')) {
				fs.copyFileSync(path.join(ctx.host, name.trim()), path.join(dir, name.trim()));
			}
		}
	}
	return dir;
}

/*
 *	A fresh directory of the build directory with package.json JSON in
 *	it (another kind of project), and plug-ins: my-plugin.js (a copy of
 *	the test plug-in), broken.js (a syntax error), thrower.js (its
 *	function throws), meta.js (resolves "." against import.meta.url
 *	when it is loaded; its test_add adds only when that gave the
 *	directory's own address, and gives -1 otherwise).
 */
export function packageDir(ctx, name, json) {
	const dir = ctx.file('package-' + name);
	const own = JSON.stringify(pathToFileURL(dir).href + '/');

	fs.rmSync(dir, { recursive: true, force: true });
	fs.mkdirSync(dir);
	fs.writeFileSync(path.join(dir, 'package.json'), json);
	fs.copyFileSync(ctx.plugin, path.join(dir, 'my-plugin.js'));
	fs.writeFileSync(path.join(dir, 'broken.js'), 'const Broken = (rt) => ({ name: "broken", imports: { );\n\nexport default Broken;\n');
	fs.writeFileSync(path.join(dir, 'thrower.js'), 'const Thrower = (rt) => ({ name: "thrower", imports: { test_add: () => { throw new Error("thrown"); } } });\n\nexport default Thrower;\n');
	fs.writeFileSync(path.join(dir, 'meta.js'), `const BASE = new URL('.', import.meta.url).href;\nconst Meta = (rt) => ({ name: "meta", imports: { test_add: (a, b) => (BASE === ${own} ? a + b : -1) } });\n\nexport default Meta;\n`);
	return dir;
}

export default function register(test) {
	//{{{  the basics
	test('output, exit status, arguments, environment, working directory', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'out:hello', 'err:oops', 'argv', 'env:PWD', 'env:GREETING', 'cwd', 'tty', 'ctors', 'clocks', 'random', 'out:h\u00e9llo w\u00f6rld', 'exit:3'], { env: { GREETING: 'hi there' } });

		ended(r, 3, 'oops\n');
		assert.equal(r.stdout, `hello\nargv0 ${ctx.wasm.fake.replace(/\.wasm$/, '')}\nenv PWD=${ctx.build}\nenv GREETING=hi there\ncwd ${ctx.build}\ntty 0 0 0\nconstructors ran 1 time(s)\nclocks ok\nrandom ok\nh\u00e9llo w\u00f6rld\n`);
	});
	test('the program is named as it was called, without .wasm, or as RAZOR_WASM_NAME says', async (ctx) => {
		let r = await ctx.run(['fake.wasm', 'argv']);

		ended(r);
		assert.equal(r.stdout, 'argv0 fake\n');
		r = await ctx.run(['--', './fake.wasm', 'argv', 'out:--plugin', 'out:-x']);
		ended(r);
		assert.equal(r.stdout, 'argv0 ./fake\n--plugin\n-x\n');
		/* what the driver's launcher script says when it was started through a symbolic link: for the host only */
		r = await ctx.run(['fake.wasm', 'argv', 'env:RAZOR_WASM_NAME'], { env: { RAZOR_WASM_NAME: 'bin/link' } });
		ended(r);
		assert.equal(r.stdout, 'argv0 bin/link\nenv RAZOR_WASM_NAME is not set\n');
	});
	test('the command line of the launcher itself', async (ctx) => {
		let r = await ctx.run([]);

		ended(r, 64, null);
		assert.match(r.stderr, /^usage: razor-node\.mjs \[--plugin FILE\]\.\.\. PROG\.wasm \[ARGUMENT\]\.\.\.\n$/);
		r = await ctx.run(['--frobnicate', ctx.wasm.fake]);
		ended(r, 64, null);
		assert.match(r.stderr, /^razor: unknown option --frobnicate\nusage: /);
		r = await ctx.run(['--plugin']);
		ended(r, 64, null);
		assert.match(r.stderr, /^razor: --plugin needs a file name\nusage: /);
		r = await ctx.run(['--help']);
		ended(r, 0);
		assert.match(r.stdout, /^usage: razor-node\.mjs /);
	});
	test('a file that is not a Razor program: a reason and status 126', async (ctx) => {
		const text = ctx.file('notwasm.wasm'), empty = ctx.file('empty.wasm');
		let r;

		fs.writeFileSync(text, 'this is not WebAssembly\n');
		fs.writeFileSync(empty, Uint8Array.of(0, 0x61, 0x73, 0x6d, 1, 0, 0, 0));
		r = await ctx.run(['nosuch.wasm']);
		ended(r, 126, 'razor: nosuch.wasm: no such file\n');
		r = await ctx.run([text]);
		ended(r, 126, null);
		assert.match(r.stderr, /^razor: .*notwasm\.wasm: not a WebAssembly module \(.*\)\n$/);
		r = await ctx.run([empty]);
		ended(r, 126, `razor: ${empty}: not a Razor program (it does not export razor_abi)\n`);
		r = await ctx.run([ctx.wasm.fakeabi, 'out:never']);
		ended(r, 126, `razor: ${ctx.wasm.fakeabi}: it was built for version 99 of the Razor host interface; this host knows version 1\n`);
		assert.equal(r.stdout, '');
		r = await ctx.run([ctx.wasm.fakeenv, 'out:never']);
		ended(r, 126, `razor: ${ctx.wasm.fakeenv}: it imports the function env.foreign, which no Razor host provides\n`);
	});
	//}}}
	//{{{  time
	test('a sleeping program wakes on time, a computing one is not held up', async (ctx) => {
		await notLate(250, async () => {
			const r = await ctx.run([ctx.wasm.fake, 'stamp', 'sleep:150', 'stamp:10']);

			ended(r);
			assert.ok(elapsed(r.stdout) >= 150, r.stdout);
			return elapsed(r.stdout);
		});
		await notLate(150, async () => {
			const r = await ctx.run([ctx.wasm.fake, 'stamp', 'busy:80', 'stamp:10']);

			ended(r);
			assert.ok(elapsed(r.stdout) >= 80, r.stdout);
			return elapsed(r.stdout);
		});
	});
	test('sleeps shorter than a timer can time are still right', async (ctx) => {
		await notLate(45, async () => {
			const r = await ctx.run([ctx.wasm.fake, 'stamp', ...new Array(20).fill('sleep:1'), 'stamp']);

			ended(r);
			assert.ok(elapsed(r.stdout) >= 20, r.stdout);
			return elapsed(r.stdout);
		});
	});
	test('C code that waits in poll', async (ctx) => {
		await notLate(80, async () => {
			const r = await ctx.run([ctx.wasm.fake, 'stamp', 'pollsleep:60', 'stamp:10']);

			ended(r);
			assert.match(r.stdout, /^pollsleep ok\nelapsed \d+ ms\n$/);
			assert.ok(elapsed(r.stdout) >= 60, r.stdout);
			return elapsed(r.stdout);
		});
	});
	//}}}
	//{{{  standard input
	test('keys from a pipe, then end of input for ever', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'keys:2', 'key', 'key'], { input: 'ab' });

		ended(r);
		assert.equal(r.stdout, 'key 97\nkey 98\nkey eof\nkey eof\n');
	});
	test('a pipe is read to its end', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'echo'], { input: 'hello\nworld\n' });

		ended(r);
		assert.equal(r.stdout, 'hello\nworld\n[end of input]\n');
	});
	test('much input through a pipe arrives complete and in order', async (ctx) => {
		const line = 'the quick brown fox jumps over the lazy dog 0123456789\n';
		const input = line.repeat(Math.ceil(400000 / line.length));
		const r = await ctx.run([ctx.wasm.fake, 'echo'], { input });

		ended(r);
		assert.equal(r.stdout.length, input.length + '[end of input]\n'.length);
		assert.ok(r.stdout === input + '[end of input]\n', 'the output differs from the input');
	});
	test('input that the program does not take stays with whoever sends it', async (ctx) => {
		/* 8 MiB for a program that reads one key and then sleeps: the launcher stops reading when it holds enough */
		const piece = Buffer.alloc(65536, 'x'), pieces = 128;
		const p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'key', 'sleep:1200', 'exit:5'], { keepStdin: true });
		let taken, r;

		for (let i = 0; i < pieces; i++) {
			p.child.stdin.write(piece);
		}
		await p.waitOut('key 120\n');
		await sleep(500);
		taken = pieces * piece.length - p.child.stdin.writableLength;
		assert.ok(taken > 0 && taken <= 1 << 20, `${taken} bytes were taken from the pipe for a program that read one`);
		r = await p.done;
		ended(r, 5);
		assert.equal(r.stdout, 'key 120\n');
	});
	test('standard input from a file, and from /dev/null', async (ctx) => {
		const file = ctx.file('input.txt');
		const text = 'line one\nline two\n'.repeat(6000);
		let fd, r;

		fs.writeFileSync(file, text);
		fd = fs.openSync(file, 'r');
		try {
			r = await ctx.run([ctx.wasm.fake, 'echo'], { stdin: fd });
		} finally {
			fs.closeSync(fd);
		}
		ended(r);
		assert.ok(r.stdout === text + '[end of input]\n', 'the output differs from the file');
		fd = fs.openSync('/dev/null', 'r');
		try {
			r = await ctx.run([ctx.wasm.fake, 'key', 'key'], { stdin: fd });
		} finally {
			fs.closeSync(fd);
		}
		ended(r);
		assert.equal(r.stdout, 'key eof\nkey eof\n');
	});
	test('standard descriptors that are closed: end of input, output dropped, the status as it was', async (ctx) => {
		const sh = (script) => ctx.start('/bin/sh', ['-c', script], { env: { NODE: ctx.node, LAUNCHER: ctx.launcher, PROG: ctx.wasm.fake } }).done;
		let r;

		r = await sh('"$NODE" "$LAUNCHER" "$PROG" key gets say:after <&-');
		ended(r);
		assert.equal(r.stdout, 'key eof\ngets: end of input\nafter\n');
		r = await sh('"$NODE" "$LAUNCHER" "$PROG" say:one out:two err:three exit:4 >&-');
		ended(r, 4, 'three\n');
		assert.equal(r.stdout, '');
		r = await sh('"$NODE" "$LAUNCHER" "$PROG" say:one err:three trap 2>&-');
		ended(r, 134, '');
		assert.equal(r.stdout, 'one\n');
	});
	test('a program that does not read leaves the input to the next command', async (ctx) => {
		const script = `printf 'one\\ntwo\\nthree\\n' | while read t; do "$NODE" "$LAUNCHER" "$PROG" "out:$t" sleep:20; done`;
		const r = await ctx.start('/bin/sh', ['-c', script], { env: { NODE: ctx.node, LAUNCHER: ctx.launcher, PROG: ctx.wasm.fake } }).done;

		ended(r);
		assert.equal(r.stdout, 'one\ntwo\nthree\n');
	});
	test('a program that does not read leaves a file to the next command', async (ctx) => {
		const script = `"$NODE" "$LAUNCHER" "$PROG" out:start; cat`;
		const file = ctx.file('shared.txt');
		let fd, r;

		fs.writeFileSync(file, 'for cat\n');
		fd = fs.openSync(file, 'r');
		try {
			r = await ctx.start('/bin/sh', ['-c', script], { stdin: fd, env: { NODE: ctx.node, LAUNCHER: ctx.launcher, PROG: ctx.wasm.fake } }).done;
		} finally {
			fs.closeSync(fd);
		}
		ended(r);
		assert.equal(r.stdout, 'start\nfor cat\n');
	});
	test('a program that reads keys from a file takes just those: the next command reads on from there', async (ctx) => {
		const script = `"$NODE" "$LAUNCHER" "$PROG" keys:2; cat`;
		const file = ctx.file('shared2.txt');
		let fd, r;

		fs.writeFileSync(file, 'abcdef\nsecond line\n');
		fd = fs.openSync(file, 'r');
		try {
			r = await ctx.start('/bin/sh', ['-c', script], { stdin: fd, env: { NODE: ctx.node, LAUNCHER: ctx.launcher, PROG: ctx.wasm.fake } }).done;
		} finally {
			fs.closeSync(fd);
		}
		ended(r);
		assert.equal(r.stdout, 'key 97\nkey 98\ncdef\nsecond line\n');
	});
	test('C code that reads a file through stdio takes what the C library asks for, not all of it', async (ctx) => {
		const script = `"$NODE" "$LAUNCHER" "$PROG" gets; cat`;
		const file = ctx.file('shared3.txt');
		const text = 'first\n' + 'the rest of a file that is longer than any buffer of the C library\n'.repeat(300);
		let fd, r, rest;

		fs.writeFileSync(file, text);
		fd = fs.openSync(file, 'r');
		try {
			r = await ctx.start('/bin/sh', ['-c', script], { stdin: fd, env: { NODE: ctx.node, LAUNCHER: ctx.launcher, PROG: ctx.wasm.fake } }).done;
		} finally {
			fs.closeSync(fd);
		}
		ended(r);
		assert.ok(r.stdout.startsWith('line "first"\n'));
		rest = r.stdout.slice('line "first"\n'.length);
		assert.ok(rest.length > text.length / 2 && rest.length < text.length - 5 && text.endsWith(rest), `the next command got ${rest.length} of ${text.length} bytes`);
	});
	test('C code that reads through stdio after the keyboard was in use gets everything, in order', async (ctx) => {
		const line = (n) => `${String(n).padStart(7, '0')} the quick brown fox jumps over the lazy dog\n`;
		const input = Array.from({ length: 6000 }, (unused, n) => line(n)).join('');
		const rest = Buffer.from(input.slice(1));
		let sum = 0, r;

		for (const b of rest) {
			sum = (Math.imul(sum, 31) + b) >>> 0;
		}
		/* while the program sleeps, more input arrives than the launcher keeps ready */
		r = await ctx.run([ctx.wasm.fake, 'keys:1', 'sleep:300', 'slurp'], { input });
		ended(r);
		assert.equal(r.stdout, `key 48\nslurp ${rest.length} bytes, sum ${sum}\n`);
	});
	test('C code that reads without asking blocks until there is input, as natively', async (ctx) => {
		let p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', 'gets', 'gets', 'say:after'], { keepStdin: true });
		let r;

		await p.waitOut('ready');
		await sleep(150);
		assert.equal(p.out(), 'ready\n');
		p.child.stdin.write('hello\n');
		await p.waitOut('line "hello"');
		await sleep(100);
		assert.doesNotMatch(p.out(), /after/);
		p.child.stdin.end();
		r = await p.done;
		ended(r);
		assert.equal(r.stdout, 'ready\nline "hello"\ngets: end of input\nafter\n');

		p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', 'pollin', 'key'], { keepStdin: true });
		await p.waitOut('ready');
		await sleep(100);
		p.child.stdin.write('x');
		r = await p.done;
		ended(r);
		assert.match(r.stdout, /^ready\npollin 1 revents \d+\nkey 120\n$/);
	});
	test('C code that polls with a time limit sees the input that is there, and what arrives while it polls, as natively', async (ctx) => {
		let r = await ctx.run([ctx.wasm.fake, 'pollwait:200:5'], { input: 'hello\n' });
		let p, m;

		ended(r);
		assert.equal(r.stdout, 'pollwait: input at poll 1: "hello"\n');
		/* a poll that only asks */
		r = await ctx.run([ctx.wasm.fake, 'pollwait:0:1'], { input: 'at once\n' });
		ended(r);
		assert.equal(r.stdout, 'pollwait: input at poll 1: "at once"\n');
		/* the C code does not go back to the host between its polls */
		p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', 'pollwait:100:50', 'pollwait:100:50'], { keepStdin: true });
		await p.waitOut('ready');
		await sleep(300);
		p.child.stdin.write('later\n');
		await p.waitOut('later');
		p.child.stdin.end();
		r = await p.done;
		ended(r);
		m = /^ready\npollwait: input at poll (\d+): "later"\npollwait: end of input at poll 1\n$/.exec(r.stdout);
		assert.ok(m && Number(m[1]) >= 2, r.stdout);
	});
	test('C code that polls with a time limit and gets nothing has waited the time, no more', async (ctx) => {
		await notLate(450, async () => {
			const r = await ctx.run([ctx.wasm.fake, 'stamp', 'pollwait:100:3', 'stamp:10'], { keepStdin: true });

			ended(r);
			assert.match(r.stdout, /^pollwait: nothing in 3 poll\(s\)\nelapsed \d+ ms\n$/);
			assert.ok(elapsed(r.stdout) >= 300, r.stdout);
			return elapsed(r.stdout);
		});
	});
	test('a read that must not block gets EAGAIN from a silent pipe', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'nonblock', 'exit:0'], { keepStdin: true });

		ended(r);
		assert.equal(r.stdout, 'nonblock read -1 EAGAIN\n');
	});
	//}}}
	//{{{  output
	test('what the C library still holds is written at exit', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'out:buffered', 'lines:3', 'exit:4']);

		ended(r, 4);
		assert.equal(r.stdout, 'buffered\nline 1 of output\nline 2 of output\nline 3 of output\n');
	});
	test('8 MiB into a pipe that is read late arrive complete', async (ctx) => {
		const p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'big:8192', 'exit:3']);
		let r;

		p.child.stdout.pause();
		await sleep(1000);
		p.child.stdout.resume();
		r = await p.done;
		ended(r, 3);
		assert.equal(r.stdout.length, 8192 * 1024);
		assert.ok(r.stdout.startsWith('00000000 abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ01\n'));
		assert.ok(r.stdout.endsWith('\n00131071 abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ01\n'));
	});
	test('8 MiB arrive complete also in a pipe that has become non-blocking (a plug-in used console.log)', async (ctx) => {
		const p = ctx.start(ctx.node, [ctx.launcher, '--plugin', ctx.plugin, ctx.wasm.fakeplug, 'stream', 'big:8192', 'exit:3']);
		let r;

		p.child.stdout.pause();
		await sleep(1000);
		p.child.stdout.resume();
		r = await p.done;
		ended(r, 3);
		assert.equal(r.stdout.length, 8192 * 1024);
		assert.ok(r.stdout.endsWith('\n00131071 abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ01\n'));
	});
	test('a reader that goes away ends the program silently with status 0', async (ctx) => {
		let p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'big:4096', 'exit:3']);
		let r;

		p.child.stdout.once('data', () => p.child.stdout.destroy());
		r = await p.done;
		ended(r, 0);
		/* the same when it is the error output that nobody reads any more */
		p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', 'sleep:300', 'err:nobody reads this', 'say:never', 'exit:3']);
		await p.waitOut('ready\n');
		p.child.stderr.destroy();
		r = await p.done;
		ended(r, 0);
		assert.equal(r.stdout, 'ready\n');
	});
	//}}}
	//{{{  the end of the program
	test('exit from each entry', async (ctx) => {
		let r = await ctx.run([ctx.wasm.fake, 'out:never'], { env: { FAKE_INIT_EXIT: '5' } });

		ended(r, 5);
		assert.equal(r.stdout, 'exit from init\n');
		ended(await ctx.run([ctx.wasm.fake, '_exit:6']), 6);
		ended(await ctx.run([ctx.wasm.fake, 'exit:255']), 255);
		ended(await ctx.run([ctx.wasm.fake, 'out:falls off the end']), 0);
		r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'exit-in-event:7', 'post:256', 'out:never']);
		ended(r, 7);
		assert.equal(r.stdout, 'exit from razor_event\n');
		r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'exit-in-event:7', 'later:256:20', 'wait:512']);
		ended(r, 7);
		ended(await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'exit-in-event:7', 'swallow:256', 'out:never']), 7);
		ended(await ctx.run([ctx.wasm.fake, 'exit-in-waiting:8', 'sleep:10']), 8);
		ended(await ctx.run([ctx.wasm.fake, 'exit-in-delay:9', 'sleep:10']), 9);
	});
	test('a trap: razor: fatal: <message> and status 134', async (ctx) => {
		let r = await ctx.run([ctx.wasm.fake, 'out:before', 'trap', 'out:after']);

		ended(r, 134, 'razor: fatal: unreachable\n');
		assert.equal(r.stdout, 'before\n');
		r = await ctx.run([ctx.wasm.fake, 'overflow']);
		ended(r, 134, null);
		assert.match(r.stderr, /^razor: fatal: .*stack.*\n$/);
		r = await ctx.run([ctx.wasm.fake, 'wild']);
		ended(r, 134, null);
		assert.match(r.stderr, /^razor: fatal: memory access out of bounds/);
		ended(await ctx.run([ctx.wasm.fake], { env: { FAKE_INIT_TRAP: '1' } }), 134, 'razor: fatal: unreachable\n');
		ended(await ctx.run([ctx.wasm.fake], { env: { FAKE_INIT_FAIL: '4' } }), 134, 'razor: fatal: razor_host_init failed (4)\n');
	});
	test('something that goes wrong in the host itself is fatal as well', async (ctx) => {
		const r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'say:ready', 'throwlater:50', 'sleep:5000', 'say:never']);

		ended(r, 134, 'razor: fatal: thrown later by the test plug-in\n');
		assert.equal(r.stdout, 'ready\n');
	});
	test('a program that waits for what cannot come is reported, not left hanging', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'out:x', 'flush', 'wait:256']);

		ended(r, 134, 'razor: fatal: the program waits for an event that cannot happen any more\n');
		assert.equal(r.stdout, 'x\n');
	});
	for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP', 'SIGQUIT']) {
		test(`${signal} ends the program with status 0: computing, sleeping, waiting for a key`, async (ctx) => {
			for (const steps of [['spin'], ['sleep:60000'], ['keys:1']]) {
				const p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', ...steps], { keepStdin: true });
				let r;

				await p.waitOut('ready');
				await sleep(50);
				p.child.kill(signal);
				r = await p.done;
				ended(r, 0);
				assert.equal(r.stdout, 'ready\n');
			}
		});
	}
	/*
	 * C code that waits in a loop of short waits (a poll with a time
	 * limit of 10 ms, or 0), without going back to the host: from the
	 * first wait that begins 20 ms after the first, a signal acts at
	 * once, by itself, as during one long wait.
	 */
	for (const [what, steps] of [['with a short time limit', ['pollwait:10:150', 'say:never', 'sleep:5000', 'exit:3']], ['without end, each poll only asking', ['pollwait:0:2000000000', 'say:never']]]) {
		test(`SIGTERM ends C code at once that polls in a loop ${what}, by the signal itself`, async (ctx) => {
			await notLate(100, async () => {
				const p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', ...steps], { keepStdin: true });
				let r, ms;

				await p.waitOut('ready');
				await sleep(500);
				({ r, ms } = await afterSignal(p, 'SIGTERM'));
				assert.equal(r.signal, 'SIGTERM', `status ${r.status}, output ${JSON.stringify(r.stdout)}`);
				assert.equal(r.stdout, 'ready\n');
				return ms;
			});
		});
	}
	test('a signal when C code waits once in each slice: status 0, when the program is back in the host', async (ctx) => {
		/* one poll of 10 ms, then back to the host; and 30 ms of computing, then a poll that only asks */
		for (const cycle of [['pollwait:10:1', 'sleep:1'], ['work:30', 'pollwait:0:1', 'sleep:1']]) {
			const p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'say:ready', ...new Array(150).fill(cycle).flat(), 'say:done', 'exit:3'], { keepStdin: true });
			let r;

			await p.waitOut('ready');
			await sleep(500);
			({ r } = await afterSignal(p, 'SIGTERM'));
			ended(r, 0);
			assert.match(r.stdout, /^ready\n(pollwait: nothing in 1 poll\(s\)\n)+$/);
		}
	});
	test('a signal after a loop of short polls of C code in an earlier slice: status 0, computing, sleeping, waiting for a key', async (ctx) => {
		/* the five polls of 10 ms take the handler away, and the sleep after them takes the program back to the host, which puts it back */
		for (const steps of [['spin'], ['sleep:60000'], ['keys:1']]) {
			const p = ctx.start(ctx.node, [ctx.launcher, ctx.wasm.fake, 'pollwait:10:5', 'sleep:1', 'say:ready', ...steps], { keepStdin: true });
			let r;

			await p.waitOut('ready');
			await sleep(50);
			({ r } = await afterSignal(p, 'SIGTERM'));
			ended(r, 0);
			assert.equal(r.stdout, 'pollwait: nothing in 5 poll(s)\nready\n');
		}
	});
	//}}}
	//{{{  plug-ins
	test('plug-in named by --plugin: its functions, events at once and later, its hooks', async (ctx) => {
		const r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'caps', 'add:2:40', 'upper:h\u00e9llo', 'sum', 'post:256', 'wait:256', 'stamp', 'later:512:60', 'wait:512', 'stamp:10', 'events'], { env: { RAZOR_TEST_TRACE: '1' } });

		ended(r, 0, 'razor: test plug-in: start\nrazor: test plug-in: exit 0\n');
		assert.match(r.stdout, /^caps 0\nadd 42\nupper 6 "H\u00c9LLO"\nsum 49998 half 2\.5\npost: 1 nested event call\(s\), pending 256\nwoke 256\nwoke 512\nelapsed \d+ ms\nevents 2 nested 1 reentered 0\n$/);
		/* later, not at once (how exact a timer of the plug-in's is, is node's affair: it can fire some milliseconds early) */
		assert.ok(elapsed(r.stdout) >= 40 && elapsed(r.stdout) <= 1000, r.stdout);
	});
	test('plug-ins named in RAZOR_WASM_PLUGINS and with --plugin=FILE', async (ctx) => {
		let r = await ctx.run([ctx.wasm.fakeplug, 'add:1:1'], { env: { RAZOR_WASM_PLUGINS: ctx.plugin } });

		ended(r);
		assert.equal(r.stdout, 'add 2\n');
		r = await ctx.run([`--plugin=${ctx.plugin}`, ctx.wasm.fakeplug, 'add:1:2']);
		ended(r);
		assert.equal(r.stdout, 'add 3\n');
		r = await ctx.run([ctx.wasm.fakeplug, 'add:1:1'], { env: { RAZOR_WASM_PLUGINS: [ctx.plugin, 'nosuch-plugin.js'].join(path.delimiter) } });
		ended(r, 126, `razor: ${ctx.wasm.fakeplug}: plug-in nosuch-plugin.js: no such file\n`);
	});
	test('a plug-in is an ES module whatever package.json lies above it, and node says nothing about that', async (ctx) => {
		for (const [kind, json] of [['untyped', '{ "name": "project" }\n'], ['commonjs', '{ "name": "project", "type": "commonjs" }\n']]) {
			const dir = packageDir(ctx, kind, json), file = path.join(dir, 'my-plugin.js'), thrower = path.join(dir, 'thrower.js');
			let r, factory;

			r = await ctx.run(['--plugin', file, ctx.wasm.fakeplug, 'caps', 'add:2:3']);
			ended(r);
			assert.equal(r.stdout, 'caps 0\nadd 5\n');
			r = await ctx.run([ctx.wasm.fakeplug, 'add:1:1'], { env: { RAZOR_WASM_PLUGINS: file } });
			ended(r);
			assert.equal(r.stdout, 'add 2\n');
			/* loaded under its own address: import.meta.url is the file's */
			r = await ctx.run(['--plugin', path.join(dir, 'meta.js'), ctx.wasm.fakeplug, 'add:2:3']);
			ended(r);
			assert.equal(r.stdout, 'add 5\n');
			/* a mistake is reported as for any other plug-in */
			r = await ctx.run(['--plugin', path.join(dir, 'broken.js'), ctx.wasm.fakeplug, 'out:never']);
			ended(r, 126, `razor: ${ctx.wasm.fakeplug}: plug-in ${path.join(dir, 'broken.js')}: Unexpected token ')'\n`);
			/* stack traces name the file */
			factory = await importPlugin(thrower);
			assert.throws(() => factory().imports.test_add(), (e) => e.stack.includes(`(${pathToFileURL(thrower).href}:1:`));
		}
	});
	test('a node without module.registerHooks loads a plug-in from its text, under a data: address', async (ctx) => {
		const dir = packageDir(ctx, 'nohooks', '{ "name": "project", "type": "commonjs" }\n');
		/* node:module as a node before 22.15 (or a 23 before 23.5) has it */
		const older =['--import', 'data:text/javascript,delete process.getBuiltinModule("node:module").registerHooks;'];
		let r;

		r = await ctx.start(ctx.node, [...older, ctx.launcher, '--plugin', path.join(dir, 'my-plugin.js'), ctx.wasm.fakeplug, 'caps', 'add:2:3']).done;
		ended(r);
		assert.equal(r.stdout, 'caps 0\nadd 5\n');
		r = await ctx.start(ctx.node, [...older, ctx.launcher, '--plugin', path.join(dir, 'broken.js'), ctx.wasm.fakeplug, 'out:never']).done;
		ended(r, 126, `razor: ${ctx.wasm.fakeplug}: plug-in ${path.join(dir, 'broken.js')}: Unexpected token ')'\n`);
		/* import.meta.url is that address: nothing can be resolved against it */
		r = await ctx.start(ctx.node, [...older, ctx.launcher, '--plugin', path.join(dir, 'meta.js'), ctx.wasm.fakeplug, 'add:2:3']).done;
		ended(r, 126, `razor: ${ctx.wasm.fakeplug}: plug-in ${path.join(dir, 'meta.js')}: Invalid URL\n`);
	});
	test('--plugin comes before RAZOR_WASM_PLUGINS where both provide a function', async (ctx) => {
		const other = ctx.file('other-plugin.js');
		let r;

		fs.writeFileSync(other, 'const Other = (rt) => ({ name: "other", imports: { test_add: () => 1000 } });\n\nexport default Other;\n');
		r = await ctx.run(['--plugin', other, ctx.wasm.fakeplug, 'add:1:1', 'sum'], { env: { RAZOR_WASM_PLUGINS: ctx.plugin } });
		ended(r);
		assert.equal(r.stdout, 'add 1000\nsum 49998 half 2.5\n');
		r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'add:1:1'], { env: { RAZOR_WASM_PLUGINS: other } });
		ended(r);
		assert.equal(r.stdout, 'add 2\n');
	});
	test('plug-ins next to the host are found by themselves (and FILES is all the host needs)', async (ctx) => {
		const dir = stage(ctx);
		let r;

		r = await ctx.runNode(path.join(dir, 'razor-node.mjs'), [ctx.wasm.fakeplug, 'caps', 'add:1:2']);
		ended(r, 1, 'razor: razor.test_add is not available in this host\n');
		fs.copyFileSync(ctx.plugin, path.join(dir, 'razor-plugin-test.js'));
		try {
			r = await ctx.runNode(path.join(dir, 'razor-node.mjs'), [ctx.wasm.fakeplug, 'caps', 'add:1:2']);
		} finally {
			fs.rmSync(path.join(dir, 'razor-plugin-test.js'));
		}
		ended(r);
		assert.equal(r.stdout, 'caps 0\nadd 3\n');
	});
	test('the host runs through links to its files from another directory, as a separate build directory has them', async (ctx) => {
		const dir = ctx.file('links'), page = path.join(dir, 'page.html');
		let r;

		fs.rmSync(dir, { recursive: true, force: true });
		fs.mkdirSync(dir);
		for (const name of fs.readFileSync(path.join(ctx.host, 'FILES'), 'utf8').split('\n')) {
			if (name.trim() !== '' && !name.startsWith('#')) {
				fs.symlinkSync(path.join(ctx.host, name.trim()), path.join(dir, name.trim()));
			}
		}
		r = await ctx.runNode(path.join(dir, 'razor-node.mjs'), ['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'out:linked', 'add:2:3', 'exit:2']);
		ended(r, 2);
		assert.equal(r.stdout, 'linked\nadd 5\n');
		r = await ctx.runNode(path.join(dir, 'razor-pack.mjs'), [ctx.wasm.fake, '-o', page]);
		ended(r);
		assert.ok(fs.statSync(page).size > fs.statSync(ctx.wasm.fake).size);
	});
	test('a function that nothing provides: a message and status 1 when it is called', async (ctx) => {
		let r = await ctx.run([ctx.wasm.fakeplug, 'out:fine']);

		ended(r);
		assert.equal(r.stdout, 'fine\n');
		r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'out:before', 'missing', 'out:after']);
		ended(r, 1, 'razor: razor.test_missing is not available in this host\n');
		assert.equal(r.stdout, 'before\n');
	});
	test('a plug-in that throws is fatal; a plug-in that cannot be loaded stops the start', async (ctx) => {
		const broken = ctx.file('broken-plugin.js'), wrong = ctx.file('wrong-plugin.js');
		let r = await ctx.run(['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'throw']);

		ended(r, 134, 'razor: fatal: thrown by the test plug-in\n');
		fs.writeFileSync(broken, 'const Broken = (rt) => ({ name: "broken", imports: { );\n\nexport default Broken;\n');
		fs.writeFileSync(wrong, 'const Wrong = 5;\n\nexport default Wrong;\n');
		r = await ctx.run(['--plugin', broken, ctx.wasm.fakeplug, 'out:never']);
		ended(r, 126, null);
		assert.match(r.stderr, /^razor: .*fakeplug\.wasm: plug-in .*broken-plugin\.js: .+\n$/);
		assert.equal(r.stdout, '');
		r = await ctx.run(['--plugin', wrong, ctx.wasm.fakeplug, 'out:never']);
		ended(r, 126, `razor: ${ctx.wasm.fakeplug}: plug-in ${wrong}: its default export is not a function\n`);
		/* a program that needs no plug-in does not look at them */
		r = await ctx.run(['--plugin', broken, ctx.wasm.fake, 'out:fine']);
		ended(r);
	});
	//}}}
	//{{{  files, memory
	test('files as a native program has them: relative, absolute, above the current directory', async (ctx) => {
		const dir = ctx.file('files'), absolute = ctx.file('absolute.txt');
		let r;

		fs.rmSync(dir, { recursive: true, force: true });
		fs.mkdirSync(dir);
		fs.writeFileSync(absolute, 'by its full name\n');
		r = await ctx.run([ctx.wasm.fake, 'write:a.txt:hello', 'append:a.txt:more', 'read:a.txt', 'size:a.txt', 'tail:a.txt:5', 'write:sub/b.txt:x', 'ls:.', 'remove:a.txt', 'read:a.txt', 'size:..', 'read:../absolute.txt', `read:${absolute}`, 'size:/', 'cwd'], { cwd: dir });
		ended(r);
		assert.deepEqual(r.stdout.split('\n'), [
			'write a.txt ok',
			'write a.txt ok',
			'read a.txt: "hello"',
			'read a.txt: "more"',
			'size a.txt: 11 file',
			'tail a.txt: "more" at 11',
			'write sub/b.txt: No such file or directory',
			'ls .: a.txt',
			'remove a.txt: ok',
			'read a.txt: No such file or directory',
			r.stdout.split('\n')[10],
			'read ../absolute.txt: "by its full name"',
			`read ${absolute}: "by its full name"`,
			r.stdout.split('\n')[13],
			`cwd ${dir}`,
			''
		]);
		assert.match(r.stdout.split('\n')[10], /^size \.\.: \d+ directory$/);
		assert.match(r.stdout.split('\n')[13], /^size \/: \d+ directory$/);
		assert.deepEqual(fs.readdirSync(dir), []);
	});
	test('memory that grows while the program runs', async (ctx) => {
		const r = await ctx.run([ctx.wasm.fake, 'grow:48', 'out:after']);

		ended(r);
		assert.equal(r.stdout, 'text above the old end of the memory\nafter\n');
	});
	//}}}
}
