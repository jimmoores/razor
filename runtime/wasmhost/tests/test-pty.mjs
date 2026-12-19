/*
 *	test-pty.mjs -- tests of the launcher (razor-node.mjs) on a terminal
 *	Copyright (C) 2026 The Razor developers
 *
 *	tests/ptyrun.py runs the launcher on a pseudo-terminal, plays a
 *	script of keys and signals to it and reports the output, the exit
 *	status and the terminal's mode at chosen moments.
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
import { notLate } from './test-node.mjs';

/* the modes of a terminal as a shell leaves it, and as the keyboard of a Razor program has it */
const COOKED = { echo: true, canonical: true, signals: true };
const RAW = { echo: false, canonical: false, signals: false };
const SHOW_CURSOR = '\x1b[?25h';
const SIGINT = 2, SIGTERM = 15;

/* the script went through, and the terminal is as it was */
function played(r, status) {
	assert.equal(r.error, null, `${r.error}; output ${JSON.stringify(r.output)}`);
	assert.equal(r.status, status, `status ${r.status}; output ${JSON.stringify(r.output)}`);
	assert.deepEqual(r.modes.end, COOKED, 'the terminal was not restored');
}

export default function register(add) {
	const test = (name, fn) => add(name, fn, { needs: 'python' });

	test('a program that does not use the keyboard leaves the terminal alone; output comes line by line', async (ctx) => {
		const r = await ctx.pty([{ expect: 'line 3 of output' }, { mode: 'running' }, { sleep: 150 }, { mode: 'later' }, { expect: 'done' }], [ctx.wasm.fake, 'tty', 'lines:3', 'sleep:600', 'say:done', 'exit:4']);

		played(r, 4);
		assert.deepEqual(r.modes.running, COOKED);
		assert.deepEqual(r.modes.later, COOKED);
		/* a terminal maps the line feed to CR LF itself: output processing is on */
		assert.equal(r.output, 'tty 1 1 1\r\nline 1 of output\r\nline 2 of output\r\nline 3 of output\r\ndone\r\n');
	});
	test('the first poll of the keyboard switches to raw mode; keys arrive one by one, unechoed, CR as LF', async (ctx) => {
		const r = await ctx.pty([
			{ mode: 'start' }, { expect: 'ready' }, { waitmode: { echo: false } }, { mode: 'raw' },
			{ send: 'a' }, { expect: 'key 97' }, { send: '\r' }, { expect: 'key 10' }, { send: '\n' }, { expect: 'key 10\r\nkey 10' },
			{ send: '\x1b[A' }, { expect: 'key 65' }, { send: '\x7f' }, { expect: 'key 127' }, { send: '\x01' }, { expect: 'key 1\r\n' }
		], [ctx.wasm.fake, 'say:ready', 'keys:8', 'say:bye', 'exit:5']);

		played(r, 5);
		assert.deepEqual(r.modes.start, COOKED);
		assert.deepEqual(r.modes.raw, RAW);
		assert.equal(r.output, 'ready\r\nkey 97\r\nkey 10\r\nkey 10\r\nkey 27\r\nkey 91\r\nkey 65\r\nkey 127\r\nkey 1\r\nbye\r\n' + SHOW_CURSOR);
	});
	test('the interrupt key ends the program with status 0 and is not delivered', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'x' }, { expect: 'key 120' }, { send: '\x03' }], [ctx.wasm.fake, 'say:ready', 'keys:9', 'say:never']);

		played(r, 0);
		assert.equal(r.output, 'ready\r\nkey 120\r\n' + SHOW_CURSOR);
	});
	test('the quit key ends the program with status 0 and is not delivered', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { send: '\x1c' }], [ctx.wasm.fake, 'say:ready', 'keys:9', 'say:never']);

		played(r, 0);
		assert.equal(r.output, 'ready\r\n' + SHOW_CURSOR);
	});
	test('the stop key suspends with the terminal restored; raw mode again when continued', async (ctx) => {
		const r = await ctx.pty([
			{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'x' }, { expect: 'key 120' }, { send: '\x1a' },
			{ stopped: true }, { mode: 'stopped' }, { signal: 'CONT' }, { waitmode: { echo: false } }, { mode: 'continued' },
			{ send: 'y' }, { expect: 'key 121' }, { send: '\x03' }
		], [ctx.wasm.fake, 'say:ready', 'keys:9', 'say:never']);

		played(r, 0);
		assert.deepEqual(r.modes.stopped, COOKED);
		assert.deepEqual(r.modes.continued, RAW);
		assert.equal(r.output, 'ready\r\nkey 120\r\n' + SHOW_CURSOR + 'key 121\r\n' + SHOW_CURSOR);
	});
	test('a stop signal from outside does what the stop key does', async (ctx) => {
		const r = await ctx.pty([
			{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'x' }, { expect: 'key 120' }, { signal: 'TSTP' },
			{ stopped: true }, { mode: 'stopped' }, { signal: 'CONT' }, { waitmode: { echo: false } }, { mode: 'continued' },
			{ send: 'y' }, { expect: 'key 121' }, { send: '\x03' }
		], [ctx.wasm.fake, 'say:ready', 'keys:9', 'say:never']);

		played(r, 0);
		assert.deepEqual(r.modes.stopped, COOKED);
		assert.deepEqual(r.modes.continued, RAW);
		assert.equal(r.output, 'ready\r\nkey 120\r\n' + SHOW_CURSOR + 'key 121\r\n' + SHOW_CURSOR);
	});
	for (const signal of ['TERM', 'HUP', 'INT']) {
		test(`SIG${signal} while the keyboard is in use: status 0, terminal restored, cursor shown`, async (ctx) => {
			const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { mode: 'raw' }, { signal }], [ctx.wasm.fake, 'say:ready', 'keys:9', 'say:never']);

			played(r, 0);
			assert.deepEqual(r.modes.raw, RAW);
			assert.equal(r.output, 'ready\r\n' + SHOW_CURSOR);
		});
	}
	test('a trap while the keyboard is in use: the message, status 134, terminal restored', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'q' }], [ctx.wasm.fake, 'say:ready', 'key', 'trap']);

		played(r, 134);
		assert.equal(r.output, 'ready\r\nkey 113\r\nrazor: fatal: unreachable\r\n' + SHOW_CURSOR);
	});
	test('an error of the host itself while the keyboard is in use: the message, status 134, terminal restored', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'k' }, { expect: 'fatal' }], ['--plugin', ctx.plugin, ctx.wasm.fakeplug, 'say:ready', 'key', 'throwlater:50', 'keys:9']);

		played(r, 134);
		assert.equal(r.output, 'ready\r\nkey 107\r\nrazor: fatal: thrown later by the test plug-in\r\n' + SHOW_CURSOR);
	});
	test('a message of the host starts on a line of its own', async (ctx) => {
		const r = await ctx.pty([{ expect: 'fatal' }], [ctx.wasm.fake, 'raw:unfinished', 'trap']);

		played(r, 134);
		assert.equal(r.output, 'unfinished\r\nrazor: fatal: unreachable\r\n');
	});
	test('the interrupt key in the terminal\'s ordinary mode: status 0', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { sleep: 100 }, { send: '\x03' }], [ctx.wasm.fake, 'say:ready', 'spin']);

		played(r, 0);
		assert.equal(r.output, 'ready\r\n^C');
	});
	test('C code that reads without asking gets a line as the terminal delivers it: echoed, at Enter', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { sleep: 100 }, { mode: 'reading' }, { send: 'hel' }, { sleep: 150 }, { mode: 'typed' }, { send: 'lo\r' }, { expect: 'end' }], [ctx.wasm.fake, 'say:ready', 'gets', 'say:end']);

		played(r, 0);
		assert.deepEqual(r.modes.reading, COOKED);
		assert.deepEqual(r.modes.typed, COOKED);
		assert.equal(r.output, 'ready\r\nhello\r\nline "hello"\r\nend\r\n');
	});
	test('C code that polls the terminal leaves it as it is, and sees a line when Enter is pressed, as natively', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { sleep: 300 }, { mode: 'polling' }, { send: 'abc\r' }, { expect: 'input at' }], [ctx.wasm.fake, 'say:ready', 'pollwait:200:25', 'exit:3']);

		played(r, 3);
		assert.deepEqual(r.modes.polling, COOKED);
		/* echoed by the terminal; and no cursor is shown again at the end, because nothing was switched */
		assert.match(r.output, /^ready\r\nabc\r\npollwait: input at poll \d+: "abc"\r\n$/);
	});
	test('raw mode comes when the program waits for a key, not when C code polls', async (ctx) => {
		const r = await ctx.pty([
			{ expect: 'ready' }, { sleep: 200 }, { mode: 'polling' }, { expect: 'nothing' }, { waitmode: { echo: false } }, { mode: 'keyboard' }, { send: 'x' }, { expect: 'key 120' }
		], [ctx.wasm.fake, 'say:ready', 'pollwait:100:5', 'keys:1', 'say:done']);

		played(r, 0);
		assert.deepEqual(r.modes.polling, COOKED);
		assert.deepEqual(r.modes.keyboard, RAW);
		assert.equal(r.output, 'ready\r\npollwait: nothing in 5 poll(s)\r\nkey 120\r\ndone\r\n' + SHOW_CURSOR);
	});
	test('C code that polls once the keyboard is in use: a key at once, the interrupt key ends the program with status 0', async (ctx) => {
		const r = await ctx.pty([
			{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'a' }, { expect: 'key 97' }, { sleep: 200 }, { send: 'b' }, { expect: 'input at' }, { sleep: 200 }, { send: '\x03' }
		], [ctx.wasm.fake, 'say:ready', 'key', 'pollwait:100:50', 'pollwait:100:50', 'say:never']);

		played(r, 0);
		assert.match(r.output, /^ready\r\nkey 97\r\npollwait: input at poll \d+: "b"\r\n\x1b\[\?25h$/);
	});
	test('the interrupt key ends a program at once that is blocked in a read, a sleep or a poll of C code', async (ctx) => {
		for (const step of ['gets', 'pollsleep:20000', 'pollwait:200:100']) {
			const started = Date.now();
			const r = await ctx.pty([{ expect: 'ready' }, { sleep: 150 }, { send: '\x03' }], [ctx.wasm.fake, 'say:ready', step, 'say:never']);

			/* by the signal itself: no handler can run while the process is blocked */
			played(r, -SIGINT);
			assert.equal(r.output, 'ready\r\n^C');
			assert.ok(Date.now() - started < 5000, `it took ${Date.now() - started} ms`);
		}
	});
	/*
	 * C code that waits in a loop of short waits, without going back to
	 * the host: from the first wait that begins 20 ms after the first,
	 * the signal acts at once, by itself, as during one long wait.  r.times
	 * has the moment of each step of the script, the key or the signal
	 * among them.
	 */
	test('the interrupt key ends C code at once that polls in a loop with a short time limit, in the ordinary mode', async (ctx) => {
		await notLate(100, async () => {
			const r = await ctx.pty([{ expect: 'ready' }, { sleep: 500 }, { mode: 'polling' }, { send: '\x03' }], [ctx.wasm.fake, 'say:ready', 'pollwait:10:150', 'say:never', 'sleep:5000', 'exit:3']);

			played(r, -SIGINT);
			assert.deepEqual(r.modes.polling, COOKED);
			assert.equal(r.output, 'ready\r\n^C');
			return Math.round((r.ended - r.times[3]) * 1000);
		});
	});
	test('SIGTERM ends C code at once that polls in a loop without end, each poll only asking', async (ctx) => {
		await notLate(100, async () => {
			const r = await ctx.pty([{ expect: 'ready' }, { sleep: 500 }, { signal: 'TERM' }], [ctx.wasm.fake, 'say:ready', 'pollwait:0:2000000000', 'say:never']);

			played(r, -SIGTERM);
			assert.equal(r.output, 'ready\r\n');
			return Math.round((r.ended - r.times[2]) * 1000);
		});
	});
	test('the interrupt key while C code waits for less than 20 ms between returns to the host: status 0', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { sleep: 500 }, { send: '\x03' }], [ctx.wasm.fake, 'say:ready', ...new Array(150).fill(['pollwait:10:1', 'sleep:1']).flat(), 'say:done', 'exit:3']);

		played(r, 0);
		assert.match(r.output, /^ready\r\n(pollwait: nothing in 1 poll\(s\)\r\n)*\^C(pollwait: nothing in 1 poll\(s\)\r\n)*$/);
	});
	/*
	 * Once the keyboard is in use the handler is never taken away, in a
	 * loop of short waits or in one long wait: the signal takes effect
	 * when the program is back in the host, in the sleep after the poll,
	 * and the terminal is restored.
	 */
	for (const [what, step, polls] of [['a loop of short polls', 'pollwait:10:150', 150], ['one long poll', 'pollwait:1000:1', 1]]) {
		test(`SIGTERM while C code waits in ${what} once the keyboard is in use: status 0, terminal restored`, async (ctx) => {
			const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'a' }, { expect: 'key 97' }, { sleep: 300 }, { signal: 'TERM' }], [ctx.wasm.fake, 'say:ready', 'key', step, 'sleep:5000', 'say:never', 'exit:3']);

			played(r, 0);
			assert.equal(r.output, `ready\r\nkey 97\r\npollwait: nothing in ${polls} poll(s)\r\n` + SHOW_CURSOR);
		});
	}
	test('SIGTERM once the keyboard is in use, after a loop of short polls of C code in an earlier slice: status 0, terminal restored', async (ctx) => {
		/* the five polls of 10 ms take the handler away, and the sleep after them takes the program back to the host, which puts it back */
		const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { signal: 'TERM' }], [ctx.wasm.fake, 'say:ready', 'pollwait:10:5', 'sleep:1', 'keys:9', 'say:never']);

		played(r, 0);
		assert.equal(r.output, 'ready\r\npollwait: nothing in 5 poll(s)\r\n' + SHOW_CURSOR);
	});
	test('a blocking read after the keyboard was switched to raw mode: keys, the interrupt key', async (ctx) => {
		const r = await ctx.pty([{ expect: 'ready' }, { waitmode: { echo: false } }, { send: 'a' }, { expect: 'key 97' }, { sleep: 100 }, { send: 'bc\r' }, { expect: 'line "bc"' }, { sleep: 100 }, { send: '\x03' }], [ctx.wasm.fake, 'say:ready', 'key', 'gets', 'gets', 'say:never']);

		played(r, 0);
		assert.equal(r.output, 'ready\r\nkey 97\r\nline "bc"\r\n' + SHOW_CURSOR);
	});
}
