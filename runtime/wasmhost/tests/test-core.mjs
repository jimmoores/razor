/*
 *	test-core.mjs -- tests of the run-time core (razor-rt.js), driven in
 *	this process
 *	Copyright (C) 2026 The Razor developers
 *
 *	The test module (fake.c) is loaded with a binding that records what
 *	the core asks of it, and the test is in charge of time: nothing
 *	runs until the test lets a continuation or a timer run.  That makes
 *	the rules of the run loop checkable exactly (which primitive, how
 *	often, with what delay).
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
import RazorRuntime from '../razor-rt.js';
import testPlugin from './razor-plugin-test.js';

const RUNNABLE = 0, SLEEP = 1, WAIT = 2;
const MISSING = 'razor: razor.test_missing is not available in this host\n';
const NO_WAIT = 'razor: this host cannot wait inside a read of standard input: the read sees end of input\n';

const compiledModules = new Map();
const utf8 = (text) => new TextEncoder().encode(text);

//{{{  async function rig(ctx, variant, steps, opts)
/*
 *	Loads the test module VARIANT ('fake', 'fakeplug', ...) with STEPS
 *	as its arguments and returns the rig: rt, what was written (out,
 *	stdout (), stderr ()), the calls the core made (calls), the
 *	continuations (immediate) and timers it asked for, and turn (),
 *	fire () and settle () to let them run.  opts: env, files, plugins,
 *	terminal, timerFloorUs, tick, binding (members to replace), start
 *	(false: do not start the program).
 */
async function rig(ctx, variant, steps, opts = {}) {
	const out = { 1: [], 2: [] };
	const immediate = [], timers = [];
	const calls = { schedule: 0, setTimer: 0, clearTimer: 0, stdinActivate: 0, stdinConsumed: [], afterRun: [], sleep: [], exit: [] };
	let now = 1000;

	if (!compiledModules.has(variant)) {
		compiledModules.set(variant, await WebAssembly.compile(fs.readFileSync(ctx.wasm[variant])));
	}

	const binding = {
		kind: 'test',
		args: ['fake', ...steps],
		env: opts.env || {},
		files: opts.files,
		timerFloorUs: opts.timerFloorUs ?? 5000,
		/* every reading of the clock moves it on a little, so that a program which computes makes time pass */
		now: () => (now += opts.tick ?? 0.05),
		schedule(fn) {
			calls.schedule++;
			immediate.push(fn);
		},
		setTimer(fn, ms) {
			const t = { fn, ms, at: now + ms, cleared: false, fired: false };

			calls.setTimer++;
			timers.push(t);
			return t;
		},
		clearTimer(t) {
			calls.clearTimer++;
			t.cleared = true;
		},
		sleep(ms) {
			calls.sleep.push(ms);
			now += ms;
		},
		write(fd, bytes) {
			out[fd].push(Buffer.from(bytes).toString());
			return 0;
		},
		isTerminal: () => Boolean(opts.terminal),
		stdinActivate() {
			calls.stdinActivate++;
		},
		stdinConsumed(size) {
			calls.stdinConsumed.push(size);
		},
		afterRun(status, waiting) {
			calls.afterRun.push([status, waiting]);
		},
		exit(status, fatal) {
			calls.exit.push([status, fatal]);
		},
		...opts.binding
	};
	const rt = await RazorRuntime.load(compiledModules.get(variant), { binding, plugins: opts.plugins || [] });
	const r = {
		rt, out, calls, immediate, timers, binding,
		stdout: () => out[1].join(''),
		stderr: () => out[2].join(''),
		/* the timers that are still to fire */
		live: () => timers.filter((t) => !t.cleared && !t.fired),
		/* let the next continuation run; false when none was asked for */
		turn() {
			const fn = immediate.shift();

			if (!fn) {
				return false;
			}
			fn();
			return true;
		},
		/* let the time of the earliest timer come (or only a PART of it: the timer fires early) and run it */
		fire(part = 1) {
			const t = r.live().sort((a, b) => a.at - b.at)[0];

			if (!t) {
				return false;
			}
			now += Math.max(0, t.at - now) * part;
			t.fired = true;
			t.fn();
			return true;
		},
		/* let everything run until the program has ended or waits for something from outside */
		settle() {
			let limit = 100000;

			while (!rt.dead && (r.turn() || r.fire())) {
				assert.ok(--limit > 0, 'the program does not come to rest');
			}
			return r;
		}
	};

	if (opts.start !== false) {
		rt.start();
	}
	return r;
}
//}}}

export default function register(test) {
	const withPlugin = { plugins: [testPlugin] };

	//{{{  the run loop
	test('RUNNABLE: the zero-delay primitive after every slice, never a timer', async (ctx) => {
		const r = await rig(ctx, 'fake', ['slice', 'busy:50', 'exit:0']);

		r.settle();
		assert.deepEqual(r.calls.exit, [[0, false]]);
		assert.equal(r.stdout(), 'slice 10000 us\n');
		assert.equal(r.calls.setTimer, 0);
		assert.ok(r.rt.stats.runs >= 5 && r.rt.stats.runs <= 8, `${r.rt.stats.runs} runs for 50 ms in slices of 10 ms`);
		assert.equal(r.calls.schedule, r.rt.stats.runs);
		assert.ok(r.calls.afterRun.slice(0, -1).every(([status]) => status === RUNNABLE));
	});
	test('SLEEP: a timer for the wake delay, and nothing else', async (ctx) => {
		const r = await rig(ctx, 'fake', ['sleep:50', 'exit:3']);

		assert.equal(r.turn(), true);
		assert.deepEqual(r.calls.afterRun, [[SLEEP, 0]]);
		assert.equal(r.immediate.length, 0);
		assert.equal(r.live().length, 1);
		assert.ok(r.live()[0].ms >= 45 && r.live()[0].ms <= 50, `a timer of ${r.live()[0].ms} ms for a sleep of 50`);
		assert.equal(r.calls.schedule, 1);
		r.settle();
		assert.deepEqual(r.calls.exit, [[3, false]]);
	});
	test('SLEEP below the timer floor: the zero-delay primitive instead of a timer', async (ctx) => {
		const browser = await rig(ctx, 'fake', ['sleep:3', 'exit:0'], { timerFloorUs: 5000 });
		const node = await rig(ctx, 'fake', ['sleep:3', 'exit:0'], { timerFloorUs: 1500 });

		browser.turn();
		assert.equal(browser.live().length, 0);
		assert.equal(browser.immediate.length, 1);
		browser.settle();
		assert.equal(browser.calls.setTimer, 0);
		assert.ok(browser.calls.schedule > 2);
		assert.deepEqual(browser.calls.exit, [[0, false]]);

		node.turn();
		assert.equal(node.live().length, 1);
		assert.equal(node.live()[0].ms, 2);
		assert.equal(node.immediate.length, 0);
		node.settle();
		assert.deepEqual(node.calls.exit, [[0, false]]);
	});
	test('SLEEP: a timer that fires early or late asks the program again', async (ctx) => {
		const r = await rig(ctx, 'fake', ['stamp', 'sleep:200', 'stamp:10', 'exit:0']);

		r.turn();
		assert.equal(r.fire(0.5), true);
		/* half the time has passed: the program still sleeps, for the rest */
		assert.equal(r.rt.dead, false);
		assert.equal(r.live().length, 1);
		assert.ok(r.live()[0].ms >= 95 && r.live()[0].ms <= 100, `the second timer is ${r.live()[0].ms} ms`);
		/* this one fires much too late */
		r.live()[0].at += 5000;
		r.settle();
		/* the time that really passed, whatever the timers were set to */
		assert.match(r.stdout(), /^elapsed 5(19|20)0 ms\n$/);
	});
	test('WAIT: nothing is scheduled until an event', async (ctx) => {
		const r = await rig(ctx, 'fake', ['wait:256', 'exit:0']);

		r.turn();
		assert.deepEqual(r.calls.afterRun, [[WAIT, 256]]);
		assert.equal(r.immediate.length, 0);
		assert.equal(r.live().length, 0);
		assert.equal(r.calls.setTimer, 0);
		assert.equal(r.rt.dead, false);
		r.rt.event(256);
		/* the event function only records and asks for a run: the program has not run yet */
		assert.equal(r.rt.stats.runs, 1);
		assert.equal(r.immediate.length, 1);
		r.settle();
		assert.equal(r.stdout(), 'woke 256\n');
		assert.deepEqual(r.calls.exit, [[0, false]]);
	});
	test('several events before the program runs ask for one run', async (ctx) => {
		const r = await rig(ctx, 'fake', ['wait:256', 'wait:512', 'events', 'exit:0']);

		r.turn();
		r.rt.event(256);
		r.rt.event(512);
		r.rt.event(0);
		assert.equal(r.immediate.length, 1);
		r.settle();
		assert.equal(r.stdout(), 'woke 256\nwoke 512\nevents 2 nested 0 reentered 0\n');
		assert.equal(r.rt.stats.runs, 2);
	});
	test('an event during a run that ends in WAIT: run again at once, then rest', async (ctx) => {
		const r = await rig(ctx, 'fakeplug', ['post:256', 'wait:512', 'events', 'exit:0'], withPlugin);

		r.turn();
		assert.equal(r.stdout(), 'post: 1 nested event call(s), pending 256\n');
		assert.deepEqual(r.calls.afterRun, [[WAIT, 512]]);
		assert.equal(r.rt.stats.nestedEvents, 1);
		assert.equal(r.immediate.length, 1);
		r.turn();
		assert.deepEqual(r.calls.afterRun, [[WAIT, 512], [WAIT, 512]]);
		assert.equal(r.immediate.length, 0);
		assert.equal(r.live().length, 0);
		r.rt.event(512);
		r.settle();
		assert.match(r.stdout(), /woke 512\nevents 2 nested 1 reentered 0\n$/);
	});
	test('an event during a run that ends in SLEEP: run again at once', async (ctx) => {
		const r = await rig(ctx, 'fakeplug', ['post:256', 'sleep:500', 'exit:0'], withPlugin);

		r.turn();
		assert.deepEqual(r.calls.afterRun, [[SLEEP, 0]]);
		assert.equal(r.immediate.length, 1);
		assert.equal(r.live().length, 0);
		r.turn();
		assert.equal(r.immediate.length, 0);
		assert.equal(r.live().length, 1);
	});
	test('an event while the program sleeps: the timer goes, the program runs', async (ctx) => {
		const r = await rig(ctx, 'fake', ['sleep:1000', 'exit:0']);
		let first;

		r.turn();
		first = r.live()[0];
		r.rt.event(1);
		assert.equal(first.cleared, true);
		assert.equal(r.calls.clearTimer, 1);
		assert.equal(r.immediate.length, 1);
		r.turn();
		assert.equal(r.live().length, 1);
		assert.ok(r.live()[0].ms >= 990 && r.live()[0].ms <= 1000);
		/* a timer that fires although it was cleared does nothing */
		first.fn();
		assert.equal(r.rt.stats.runs, 2);
		assert.equal(r.immediate.length, 0);
	});
	test('an event before the program is started is delivered when it has booted', async (ctx) => {
		const r = await rig(ctx, 'fake', ['wait:256', 'exit:0'], { start: false });

		r.rt.event(256);
		assert.equal(r.rt.stats.events, 0);
		r.rt.start();
		r.settle();
		assert.equal(r.stdout(), 'woke 256\n');
	});
	test('start a second time does nothing', async (ctx) => {
		const r = await rig(ctx, 'fake', ['ctors', 'exit:0']);

		r.rt.start();
		assert.equal(r.calls.schedule, 1);
		r.settle();
		assert.equal(r.stdout(), 'constructors ran 1 time(s)\n');
		r.rt.start();
		assert.equal(r.calls.schedule, 1);
	});
	//}}}
	//{{{  the end of the program
	test('exit: the status, not fatal, everything stops', async (ctx) => {
		const hooks = [];
		const plugin = () => ({ name: 'hooks', imports: { test_add: (a, b) => a + b }, start: () => hooks.push('start'), exit: (status) => hooks.push('exit ' + status) });
		const r = await rig(ctx, 'fakeplug', ['add:1:2', 'sleep:1000', 'exit:0'], { plugins: [plugin], start: false });
		let timer;

		assert.deepEqual(hooks, []);
		r.rt.start();
		assert.deepEqual(hooks, ['start']);
		r.turn();
		timer = r.live()[0];
		assert.equal(r.rt.dead, false);
		assert.equal(r.rt.status, null);
		r.rt.exit(7);
		assert.equal(r.rt.dead, true);
		assert.equal(r.rt.status, 7);
		assert.equal(r.rt.fatal, false);
		assert.equal(timer.cleared, true);
		assert.deepEqual(r.calls.exit, [[7, false]]);
		assert.deepEqual(hooks, ['start', 'exit 7']);
		assert.equal(await r.rt.done, 7);
		/* nothing reaches the program any more */
		r.rt.event(1);
		r.rt.stdin.push([1]);
		r.rt.exit(9);
		timer.fn();
		assert.equal(r.rt.stats.events, 0);
		assert.equal(r.rt.stats.runs, 1);
		assert.equal(r.immediate.length, 0);
		assert.deepEqual(r.calls.exit, [[7, false]]);
	});
	test('exit from each entry: init, run, event, nested event, waiting, wake delay', async (ctx) => {
		let r = await rig(ctx, 'fake', ['out:never'], { env: { FAKE_INIT_EXIT: '5' } });

		assert.deepEqual(r.calls.exit, [[5, false]]);
		assert.equal(r.stdout(), 'exit from init\n');
		assert.equal(r.calls.schedule, 0);

		r = (await rig(ctx, 'fake', ['out:text', 'exit:3'])).settle();
		assert.deepEqual(r.calls.exit, [[3, false]]);
		assert.equal(r.stdout(), 'text\n');

		r = (await rig(ctx, 'fake', ['_exit:6'])).settle();
		assert.deepEqual(r.calls.exit, [[6, false]]);

		r = (await rig(ctx, 'fake', ['out:end'])).settle();
		assert.deepEqual(r.calls.exit, [[0, false]]);

		r = (await rig(ctx, 'fake', ['exit-in-event:7', 'wait:256'])).settle();
		assert.equal(r.rt.dead, false);
		r.rt.event(256);
		assert.deepEqual(r.calls.exit, [[7, false]]);
		assert.equal(r.stdout(), 'exit from razor_event\n');

		r = (await rig(ctx, 'fakeplug', ['exit-in-event:7', 'post:256', 'out:never'], withPlugin)).settle();
		assert.deepEqual(r.calls.exit, [[7, false]]);
		assert.equal(r.stdout(), 'exit from razor_event\n');

		r = (await rig(ctx, 'fake', ['exit-in-waiting:8', 'sleep:10'])).settle();
		assert.deepEqual(r.calls.exit, [[8, false]]);

		r = (await rig(ctx, 'fake', ['exit-in-delay:9', 'sleep:10'])).settle();
		assert.deepEqual(r.calls.exit, [[9, false]]);
	});
	test('a plug-in that swallows the exception of an exit does not keep the program alive', async (ctx) => {
		const r = (await rig(ctx, 'fakeplug', ['exit-in-event:7', 'swallow:256', 'out:never'], withPlugin)).settle();

		assert.deepEqual(r.calls.exit, [[7, false]]);
		assert.doesNotMatch(r.stdout(), /swallow returned|never/);
	});
	test('an exit inside an event, caught by something on its way out, still ends the program', async (ctx) => {
		/* the binding signals an event from inside a system call of the program, and swallows what that throws */
		let r, fired = false, reads = 0;
		const signal = () => {
			fired = true;
			try {
				r.rt.event(256);
			} catch (e) {
				/* wrong: this is the program's exit */
			}
		};

		r = await rig(ctx, 'fake', ['exit-in-event:7', 'say:hello', 'say:never'], {
			binding: {
				write(fd, bytes) {
					r.out[fd].push(Buffer.from(bytes).toString());
					if (!fired) {
						signal();
					}
					return 0;
				}
			}
		});
		r.settle();
		assert.deepEqual(r.calls.exit, [[7, false]]);
		assert.match(r.stdout(), /exit from razor_event\n$/);
		assert.doesNotMatch(r.stdout(), /never/);

		/* the same where nothing notices before the program returns to the host: then at the latest */
		fired = false;
		r = null;
		r = await rig(ctx, 'fake', ['exit-in-event:7', 'sleep:50', 'say:never'], {
			start: false,
			binding: {
				now() {
					/* the second reading of the clock in the first run: the sleep that starts */
					if (!fired && r && r.rt.stats.runs === 1 && ++reads === 2) {
						signal();
					}
					return 1000 + reads;
				}
			}
		});
		r.rt.start();
		assert.equal(r.turn(), true);
		assert.equal(fired, true);
		assert.deepEqual(r.calls.exit, [[7, false]]);
		assert.equal(r.stdout(), 'exit from razor_event\n');
		assert.equal(r.live().length, 0);
		assert.equal(r.immediate.length, 0);
	});
	test('exit asked for by host code inside a call into the program', async (ctx) => {
		let api;
		const plugin = (rt) => {
			api = rt;
			return { name: 'quit', imports: { test_add: () => api.exit(42) } };
		};
		const r = (await rig(ctx, 'fakeplug', ['say:before', 'add:1:2', 'say:after'], { plugins: [plugin] })).settle();

		assert.deepEqual(r.calls.exit, [[42, false]]);
		assert.equal(r.stdout(), 'before\n');
	});
	test('the host gives up: the same end as a trap, from outside the program and from inside a plug-in function', async (ctx) => {
		let api, exits = 0;
		const plugin = (rt) => {
			api = rt;
			return { name: 'gives-up', imports: { test_add: () => api.fail(new Error('the page has gone')) }, exit: () => exits++ };
		};
		let r = await rig(ctx, 'fakeplug', ['say:before', 'sleep:1000', 'say:after'], { plugins: [plugin], terminal: true });

		/* outside: the program sleeps, something of the host's breaks */
		assert.equal(r.turn(), true);
		assert.equal(r.live().length, 1);
		r.rt.fail(new Error('the canvas has gone'));
		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.deepEqual([r.rt.dead, r.rt.status, r.rt.fatal, exits], [true, 134, true, 1]);
		assert.equal(r.stderr(), 'razor: fatal: the canvas has gone\n');
		assert.equal(r.live().length, 0);
		assert.equal(await r.rt.done, 134);
		/* once: the program is over */
		r.rt.fail(new Error('again'));
		assert.deepEqual(r.calls.exit, [[134, true]]);

		/* inside: a function of a plug-in that the program called, with a line of output unfinished */
		r = (await rig(ctx, 'fakeplug', ['raw:partial', 'add:1:2', 'say:after'], { plugins: [plugin], terminal: true })).settle();
		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.equal(r.stdout(), 'partial');
		assert.equal(r.stderr(), '\nrazor: fatal: the page has gone\n');
		assert.equal(exits, 2);
	});
	test('a trap: razor: fatal: <message>, status 134, fatal', async (ctx) => {
		let r = (await rig(ctx, 'fake', ['say:before', 'trap', 'say:after'])).settle();

		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.equal(r.rt.fatal, true);
		assert.equal(r.stdout(), 'before\n');
		assert.equal(r.stderr(), 'razor: fatal: unreachable\n');

		r = (await rig(ctx, 'fake', ['overflow'])).settle();
		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.match(r.stderr(), /^razor: fatal: .*stack/);

		r = (await rig(ctx, 'fake', ['wild'])).settle();
		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.match(r.stderr(), /^razor: fatal: memory access out of bounds/);

		r = await rig(ctx, 'fake', [], { env: { FAKE_INIT_TRAP: '1' } });
		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.equal(r.stderr(), 'razor: fatal: unreachable\n');
	});
	test('razor_host_init that fails is fatal', async (ctx) => {
		const r = await rig(ctx, 'fake', ['out:never'], { env: { FAKE_INIT_FAIL: '4' } });

		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.equal(r.stderr(), 'razor: fatal: razor_host_init failed (4)\n');
		assert.equal(r.calls.schedule, 0);
	});
	test('an exception from a plug-in function is fatal', async (ctx) => {
		const r = (await rig(ctx, 'fakeplug', ['say:before', 'throw'], withPlugin)).settle();

		assert.deepEqual(r.calls.exit, [[134, true]]);
		assert.equal(r.stderr(), 'razor: fatal: thrown by the test plug-in\n');
		assert.equal(r.stdout(), 'before\n');
	});
	test('a message of the host starts a line of its own on a terminal', async (ctx) => {
		let r = (await rig(ctx, 'fakeplug', ['raw:partial', 'missing'], { ...withPlugin, terminal: true })).settle();

		assert.equal(r.stderr(), '\n' + MISSING);
		r = (await rig(ctx, 'fakeplug', ['raw:partial', 'missing'], withPlugin)).settle();
		assert.equal(r.stderr(), MISSING);
		r = (await rig(ctx, 'fakeplug', ['raw:whole\\n', 'missing'], { ...withPlugin, terminal: true })).settle();
		assert.equal(r.stderr(), MISSING);
	});
	//}}}
	//{{{  loading
	test('load refuses what is not a Razor program, with a reason', async (ctx) => {
		const binding = { schedule() {}, write() {}, exit() {} };
		const refuse = async (source, pattern) => {
			await assert.rejects(RazorRuntime.load(source, { binding }), (e) => {
				assert.ok(e instanceof RazorRuntime.LoadError, String(e));
				assert.match(e.message, pattern);
				return true;
			});
		};

		await refuse(utf8('this is not WebAssembly'), /^not a WebAssembly module \(/);
		await refuse(Uint8Array.of(0, 0x61, 0x73, 0x6d, 1, 0, 0, 0), /^not a Razor program \(it does not export razor_abi\)$/);
		await refuse(fs.readFileSync(ctx.wasm.fakeabi), /^it was built for version 99 of the Razor host interface; this host knows version 1$/);
		await refuse(fs.readFileSync(ctx.wasm.fakeenv), /^it imports the function env\.foreign, which no Razor host provides$/);
		await assert.rejects(RazorRuntime.load(fs.readFileSync(ctx.wasm.fake), { binding: { write() {} } }), TypeError);
	});
	test('inspect names the imports of a module', async (ctx) => {
		const plain = RazorRuntime.inspect(await WebAssembly.compile(fs.readFileSync(ctx.wasm.fake)));
		const plug = RazorRuntime.inspect(await WebAssembly.compile(fs.readFileSync(ctx.wasm.fakeplug)));

		assert.deepEqual(plain.razor, []);
		assert.ok(plain.wasi.includes('fd_write') && plain.wasi.includes('poll_oneoff') && plain.wasi.includes('proc_exit'));
		assert.ok(plug.razor.includes('host_caps') && plug.razor.includes('test_missing'));
	});
	test('the program gets its arguments and environment', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['argv', 'env:GREETING', 'env:NOTHING', 'cwd'], { env: { GREETING: 'h\u00e9llo w\u00f6rld', UNSET: undefined } })).settle();

		assert.equal(r.stdout(), 'argv0 fake\nenv GREETING=h\u00e9llo w\u00f6rld\nenv NOTHING is not set\ncwd /\n');
	});
	test('clocks, random numbers, giving way', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['clocks', 'random', 'yield'])).settle();

		assert.equal(r.stdout(), 'clocks ok\nrandom ok\nyield 0\n');
	});
	test('C code that waits in poll with a time limit blocks through the binding', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['pollsleep:30'])).settle();

		assert.equal(r.stdout(), 'pollsleep ok\n');
		assert.equal(r.calls.sleep.length, 1);
		assert.ok(r.calls.sleep[0] > 29 && r.calls.sleep[0] <= 30, `slept ${r.calls.sleep[0]} ms`);
	});
	//}}}
	//{{{  standard input
	test('stdin: the first poll activates the keyboard, once; poll and read share the queue', async (ctx) => {
		const r = await rig(ctx, 'fake', ['wait:256', 'keys:2', 'key', 'key', 'exit:0']);

		r.turn();
		assert.equal(r.rt.stdin.active, false);
		/* what arrives before the program reads is kept */
		r.rt.stdin.push([97, 98]);
		assert.equal(r.calls.stdinActivate, 0);
		assert.equal(r.rt.stdin.size, 2);
		r.rt.event(256);
		r.settle();
		assert.equal(r.calls.stdinActivate, 1);
		assert.equal(r.rt.stdin.active, true);
		assert.equal(r.stdout(), 'woke 256\nkey 97\nkey 98\n');
		assert.deepEqual(r.calls.afterRun.at(-1), [WAIT, 1]);
		assert.deepEqual(r.calls.stdinConsumed, [1, 0]);
		/* end of input: the poll says readable, the read gives nothing, and so for ever */
		r.rt.stdin.end();
		r.settle();
		assert.equal(r.stdout(), 'woke 256\nkey 97\nkey 98\nkey eof\nkey eof\n');
		assert.equal(r.calls.stdinActivate, 1);
		assert.deepEqual(r.calls.exit, [[0, false]]);
	});
	test('stdin: a key wakes a program that waits for one', async (ctx) => {
		const r = await rig(ctx, 'fake', ['echo']);

		r.settle();
		assert.deepEqual(r.calls.afterRun.at(-1), [WAIT, 1]);
		assert.equal(r.immediate.length, 0);
		r.rt.stdin.push(utf8('hi\n'));
		assert.equal(r.immediate.length, 1);
		r.settle();
		assert.equal(r.stdout(), 'hi\n');
		r.rt.stdin.push(utf8('more'));
		r.rt.stdin.end();
		r.rt.stdin.push(utf8('ignored'));
		r.settle();
		assert.equal(r.stdout(), 'hi\nmore[end of input]\n');
		assert.deepEqual(r.calls.exit, [[0, false]]);
	});
	test('stdin: a bare read with nothing queued sees end of input once, with one message', async (ctx) => {
		const r = await rig(ctx, 'fake', ['gets', 'gets', 'keys:1', 'exit:0']);

		r.settle();
		assert.equal(r.stdout(), 'gets: end of input\ngets: end of input\n');
		assert.equal(r.stderr(), NO_WAIT);
		/* a bare read does not make the program one that uses the keyboard, and the queue is not at its end */
		assert.equal(r.calls.stdinActivate, 1, 'the poll of keys:1 activates');
		assert.equal(r.rt.stdin.eof, false);
		r.rt.stdin.push([120]);
		r.settle();
		assert.match(r.stdout(), /key 120\n$/);
	});
	test('stdin: a bare read does not activate the keyboard', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['gets', 'exit:0'])).settle();

		assert.equal(r.calls.stdinActivate, 0);
		assert.equal(r.rt.stdin.active, false);
	});
	test('stdin: a bare read blocks through the binding when it can', async (ctx) => {
		const pieces = [utf8('hello\n'), null];
		const asked = [];
		const r = (await rig(ctx, 'fake', ['gets', 'gets', 'exit:0'], {
			binding: {
				stdinRead(max) {
					asked.push(max);
					return pieces.shift();
				}
			}
		})).settle();

		assert.equal(r.stdout(), 'line "hello"\ngets: end of input\n');
		assert.equal(r.stderr(), '');
		assert.equal(asked.length, 2);
		assert.equal(r.rt.stdin.eof, true);
	});
	test('stdin: a blocking read asks the binding for no more than the program asked for', async (ctx) => {
		const asked = [];
		const r = (await rig(ctx, 'fake', ['pollin', 'key', 'exit:0'], {
			binding: {
				stdinRead(max) {
					asked.push(max);
					return utf8('xyz').subarray(0, max);
				}
			}
		})).settle();

		/* the poll waits until one byte is there; nothing is taken ahead for it */
		assert.deepEqual(asked, [1]);
		assert.match(r.stdout(), /^pollin 1 revents [0-9]+\nkey 120\n$/);
	});
	test('stdin: a binding whose input never has to be waited for is asked read by read', async (ctx) => {
		const asked = [];
		const pieces = [utf8('a'), utf8('b'), utf8('c'), null];
		let activated = 0;
		const r = (await rig(ctx, 'fake', ['keys:3', 'key', 'key', 'nonblock', 'exit:0'], {
			binding: {
				stdinActivate() {
					activated++;
					return true;
				},
				stdinRead(max) {
					asked.push(max);
					return pieces.shift();
				}
			}
		})).settle();

		assert.equal(r.stdout(), 'key 97\nkey 98\nkey 99\nkey eof\nkey eof\nnonblock read 0 \n');
		/* one byte at a time, as the program reads; the end is asked for once */
		assert.deepEqual(asked, [1, 1, 1, 1]);
		assert.equal(activated, 1);
		/* it never had to wait: no run ended waiting for an event */
		assert.ok(r.calls.afterRun.every(([status]) => status !== WAIT));
		assert.equal(r.rt.stdin.eof, true);
	});
	test('stdin: a blocking read that the binding answered through the queue', async (ctx) => {
		let r = null, calls = 0;

		r = await rig(ctx, 'fake', ['gets', 'gets', 'exit:0'], {
			start: false,
			binding: {
				stdinRead() {
					if (++calls === 1) {
						r.rt.stdin.push(utf8('queued\n'));
						return new Uint8Array(0);
					}
					return null;
				}
			}
		});
		r.rt.start();
		r.settle();
		assert.equal(r.stdout(), 'line "queued"\ngets: end of input\n');
		assert.equal(calls, 2);
	});
	test('stdin: a read that must not block gets EAGAIN', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['nonblock', 'exit:0'])).settle();

		assert.equal(r.stdout(), 'nonblock read -1 EAGAIN\n');
		assert.equal(r.stderr(), '');
	});
	test('stdin: C code that waits in poll for input', async (ctx) => {
		let r = (await rig(ctx, 'fake', ['pollin', 'exit:0'], { binding: { stdinRead: () => utf8('x') } })).settle();

		assert.match(r.stdout(), /^pollin 1 revents [0-9]+\n$/);
		assert.equal(r.stderr(), '');
		r = (await rig(ctx, 'fake', ['pollin', 'exit:0'])).settle();
		assert.match(r.stdout(), /^pollin 1 revents [0-9]+\n$/);
		assert.equal(r.stderr(), NO_WAIT);
	});
	//}}}
	//{{{  what the C library is told about fds 0-2
	test('a terminal is a character device that cannot seek: isatty, a write per line', async (ctx) => {
		const r = await rig(ctx, 'fake', ['tty', 'lines:3', 'wait:256', 'exit:0'], { terminal: true });

		r.settle();
		assert.deepEqual(r.out[1], ['tty 1 1 1\n', 'line 1 of output\n', 'line 2 of output\n', 'line 3 of output\n']);
	});
	test('anything else has all rights: no isatty, output kept until it is flushed', async (ctx) => {
		const r = await rig(ctx, 'fake', ['tty', 'lines:3', 'wait:256', 'exit:0']);

		r.settle();
		/* the C library finds out with its first line, which it still writes at once */
		assert.deepEqual(r.out[1], ['tty 0 0 0\n']);
		r.rt.event(256);
		r.settle();
		assert.deepEqual(r.out[1], ['tty 0 0 0\n', 'line 1 of output\nline 2 of output\nline 3 of output\nwoke 256\n']);
	});
	test('standard error is not buffered', async (ctx) => {
		const r = await rig(ctx, 'fake', ['err:first', 'err:second', 'wait:256']);

		r.settle();
		assert.equal(r.stderr(), 'first\nsecond\n');
	});
	//}}}
	//{{{  memory
	test('memory growth: views are made afresh, old ones are dead', async (ctx) => {
		const r = await rig(ctx, 'fakeplug', ['sum', 'grow:24', 'sum', 'upper:abc', 'exit:0'], { ...withPlugin, start: false });
		const before = r.rt.memory.buffer.byteLength, stale = r.rt.bytes(0, 16);

		assert.equal(stale.length, 16);
		r.rt.start();
		r.settle();
		assert.equal(r.stdout(), 'sum 49998 half 2.5\ntext above the old end of the memory\nsum 49998 half 2.5\nupper 3 "ABC"\n');
		assert.ok(r.rt.memory.buffer.byteLength >= before + (24 << 20));
		assert.equal(stale.length, 0);
		assert.equal(r.rt.bytes(0, 16).length, 16);
		assert.equal(r.rt.bytes(before + 1024, 16).length, 16);
		assert.throws(() => r.rt.bytes(r.rt.memory.buffer.byteLength - 8, 16), RangeError);
	});
	test('the memory helpers for plug-ins', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['exit:0'])).settle();
		const rt = r.rt, at = 4096;

		rt.setI32(at, -5);
		assert.equal(rt.getI32(at), -5);
		assert.equal(rt.getU32(at), 0xfffffffb);
		assert.deepEqual([...rt.getBytes(at, 4)], [0xfb, 0xff, 0xff, 0xff]);
		rt.setF32(at, 1.5);
		assert.equal(rt.getF32(at), 1.5);
		rt.setF64(at, Math.PI);
		assert.equal(rt.getF64(at), Math.PI);
		rt.setBytes(at, [1, 0, 0, 0, 2, 0, 0, 0]);
		assert.deepEqual([...rt.words(at, 2)], [1, 2]);
		/* text: whole characters only, the number of bytes written comes back */
		assert.equal(rt.setString(at, 16, 'h\u00e9llo'), 6);
		assert.equal(rt.getString(at, 6), 'h\u00e9llo');
		assert.equal(rt.setString(at, 2, 'h\u00e9llo'), 1);
		assert.equal(rt.setString(at, 3, 'h\u00e9llo'), 3);
		assert.equal(rt.stringLength('h\u00e9llo \u20ac'), 10);
		/* a pointer above 2 GiB arrives as a negative number */
		assert.throws(() => rt.bytes(-16, 8), RangeError);
	});
	//}}}
	//{{{  the razor import module and plug-ins
	test('plug-in functions: numbers, text, word arrays', async (ctx) => {
		const r = (await rig(ctx, 'fakeplug', ['caps', 'add:2:40', 'upper:h\u00e9llo', 'sum', 'upper:' + '\u00e9'.repeat(40), 'exit:0'], withPlugin)).settle();

		assert.equal(r.stdout(), `caps 0\nadd 42\nupper 6 "H\u00c9LLO"\nsum 49998 half 2.5\nupper 62 "${'\u00c9'.repeat(31)}"\n`);
		assert.deepEqual(r.rt.plugins, ['test']);
	});
	test('a function that no plug-in provides: a message and status 1, when it is called', async (ctx) => {
		let r = (await rig(ctx, 'fakeplug', ['say:fine', 'exit:0'])).settle();

		assert.deepEqual(r.calls.exit, [[0, false]]);
		assert.equal(r.stderr(), '');
		r = (await rig(ctx, 'fakeplug', ['say:before', 'missing', 'say:after'], withPlugin)).settle();
		assert.deepEqual(r.calls.exit, [[1, false]]);
		assert.equal(r.stderr(), MISSING);
		assert.equal(r.stdout(), 'before\n');
		r = (await rig(ctx, 'fakeplug', ['caps', 'add:1:2'])).settle();
		assert.deepEqual(r.calls.exit, [[1, false]]);
		assert.equal(r.stderr(), 'razor: razor.test_add is not available in this host\n');
		assert.equal(r.stdout(), 'caps 0\n');
	});
	test('plug-ins: the first that provides a function wins; one that provides nothing needed is left out', async (ctx) => {
		const hooks = [];
		const first = () => ({ name: 'first', caps: 1, imports: { test_add: () => 111 }, start: () => hooks.push('first') });
		const second = () => ({ name: 'second', caps: 4, imports: { test_add: () => 222, test_half: (x) => x * 10 }, start: () => hooks.push('second') });
		const unused = () => ({ name: 'unused', caps: 2, imports: { test_add: () => 333, something_else: () => 0 }, start: () => hooks.push('unused'), exit: () => hooks.push('unused exit') });
		const nothing = () => undefined;
		const r = (await rig(ctx, 'fakeplug', ['add:1:2', 'caps', 'exit:0'], { plugins: [first, { file: 'second.js', factory: second }, unused, nothing] })).settle();

		assert.equal(r.stdout(), 'add 111\ncaps 5\n');
		assert.deepEqual(r.rt.plugins, ['first', 'second']);
		assert.deepEqual(hooks, ['first', 'second']);
	});
	test('plug-ins: capability bits from caps and addCaps', async (ctx) => {
		const plugin = (rt) => {
			rt.addCaps(rt.CAP.CANVAS);
			return { name: 'caps', caps: rt.CAP.DOM, imports: { test_add: (a, b) => a + b } };
		};
		const r = (await rig(ctx, 'fakeplug', ['caps', 'exit:0'], { plugins: [plugin] })).settle();

		assert.equal(r.stdout(), 'caps 3\n');
	});
	test('plug-ins: the hooks start, afterRun and exit', async (ctx) => {
		const hooks = [];
		const plugin = (rt) => ({
			name: 'hooks',
			imports: { test_add: (a, b) => a + b },
			start: () => hooks.push(`start ${rt.host.kind} ${rt.waiting()}`),
			afterRun: (status, waiting) => hooks.push(`afterRun ${status} ${waiting}`),
			exit: (status) => hooks.push(`exit ${status} ${rt.dead}`)
		});
		const r = await rig(ctx, 'fakeplug', ['add:1:2', 'wait:256', 'exit:3'], { plugins: [plugin] });

		r.settle();
		assert.equal(r.rt.waiting(), 256);
		r.rt.event(256);
		r.settle();
		assert.deepEqual(hooks, ['start test 0', 'afterRun 2 256', 'exit 3 true']);
	});
	test('plug-ins that cannot be used are refused when the program is loaded', async (ctx) => {
		const bad = async (plugins, pattern) => {
			await assert.rejects(rig(ctx, 'fakeplug', [], { plugins }), (e) => {
				assert.ok(e instanceof RazorRuntime.LoadError, String(e));
				assert.match(e.message, pattern);
				return true;
			});
		};

		await bad([() => {
			throw new Error('boom');
		}], /^plug-in .*: boom$/);
		await bad([{ file: 'x.js', factory: 5 }], /^plug-in x\.js: its default export is not a function$/);
	});
	//}}}
	//{{{  files without a file system
	test('embedded files: a read-only file system under /', async (ctx) => {
		const files = [['/data/hello.txt', utf8('first line\nsecond line\n')], ['readme', utf8('top\n')], ['/data/sub/deep.txt', utf8('deep\n')]];
		const steps = [
			'read:/data/hello.txt', 'read:readme', 'read:data/sub/deep.txt', 'size:/data/hello.txt', 'size:/data', 'size:/data/../readme',
			'ls:/', 'ls:/data', 'tail:/data/hello.txt:5', 'read:/nosuch', 'read:/readme/x',
			'write:/data/new.txt:x', 'append:/data/hello.txt:x', 'remove:/data/hello.txt', 'read:/data/hello.txt', 'exit:0'
		];
		const r = (await rig(ctx, 'fake', steps, { files })).settle();

		assert.deepEqual(r.stdout().split('\n'), [
			'read /data/hello.txt: "first line"',
			'read /data/hello.txt: "second line"',
			'read readme: "top"',
			'read data/sub/deep.txt: "deep"',
			'size /data/hello.txt: 23 file',
			'size /data: 0 directory',
			'size /data/../readme: 4 file',
			'ls /: data/ readme',
			'ls /data: hello.txt sub/',
			'tail /data/hello.txt: "line" at 23',
			'read /nosuch: No such file or directory',
			'read /readme/x: Not a directory',
			'write /data/new.txt: Read-only file system',
			'write /data/hello.txt: Read-only file system',
			'remove /data/hello.txt: Read-only file system',
			'read /data/hello.txt: "first line"',
			'read /data/hello.txt: "second line"',
			''
		]);
		assert.deepEqual(r.calls.exit, [[0, false]]);
	});
	test('no embedded files: an empty read-only file system', async (ctx) => {
		const r = (await rig(ctx, 'fake', ['read:/etc/passwd', 'write:x.txt:y', 'write:/tmp/x.txt:y', 'remove:x.txt', 'size:/', 'ls:/', 'cwd', 'exit:0'])).settle();

		assert.deepEqual(r.calls.exit, [[0, false]]);
		assert.equal(r.stderr(), '');
		assert.deepEqual(r.stdout().split('\n'), [
			'read /etc/passwd: No such file or directory',
			'write x.txt: Read-only file system',
			'write /tmp/x.txt: Read-only file system',
			'remove x.txt: Read-only file system',
			'size /: 0 directory',
			'ls /:',
			'cwd /',
			''
		]);
	});
	//}}}
}
