/*
 *	test-browser.mjs -- tests of the host in a browser: pages written by
 *	razor-pack.mjs, opened from file:// in headless Chrome and driven
 *	over the DevTools protocol (tests/cdp.mjs)
 *	Copyright (C) 2026 The Razor developers
 *
 *	A page says how far its program is in the attributes
 *	data-razor-state and data-razor-status of its document element, and
 *	window.razor has the rest (see razor-web.js).  Everything runs in
 *	real time.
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
import http from 'node:http';
import path from 'node:path';
import { notLate } from './test-node.mjs';

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

//{{{  scripts that run in the page
/*
 * Before anything of the page: count what the page asks the browser to
 * do later, and let the test say whether the tab counts as hidden.
 */
const COUNTERS = `(() => {
	const count = { timeouts: 0, zeroTimeouts: 0, intervals: 0, frames: 0, posts: 0, microtasks: 0, yields: 0 };
	const timeout = window.setTimeout, interval = window.setInterval, frame = window.requestAnimationFrame;
	const post = MessagePort.prototype.postMessage, microtask = window.queueMicrotask;

	window.razorTestCount = count;
	window.setTimeout = function (fn, ms, ...rest) {
		count.timeouts++;
		if (!(ms > 0)) {
			count.zeroTimeouts++;
		}
		return timeout.call(window, fn, ms, ...rest);
	};
	window.setInterval = function (...a) {
		count.intervals++;
		return interval.apply(window, a);
	};
	window.requestAnimationFrame = function (fn) {
		count.frames++;
		return frame.call(window, fn);
	};
	MessagePort.prototype.postMessage = function (...a) {
		count.posts++;
		return post.apply(this, a);
	};
	window.queueMicrotask = function (fn) {
		count.microtasks++;
		return microtask.call(window, fn);
	};
	if (window.scheduler && typeof window.scheduler.yield === 'function') {
		const y = window.scheduler.yield;

		window.scheduler.yield = function (...a) {
			count.yields++;
			return y.apply(this, a);
		};
	}
	Object.defineProperty(document, 'hidden', { configurable: true, get: () => window.razorTestHidden === true });
})();`;

const COUNT = '({ ...window.razorTestCount, runs: window.razor.rt.stats.runs })';

/* every key press the page sees, and whether something took it for itself */
const WATCH_KEYS = `(() => {
	window.razorTestKeys = [];
	document.addEventListener('keydown', (e) => window.razorTestKeys.push([(e.ctrlKey ? 'C-' : '') + (e.shiftKey ? 'S-' : '') + e.key, e.defaultPrevented]));
	return true;
})()`;

/* the sizes of the pieces in which keys reach the program's input queue */
const WATCH_PUSHES = `(() => {
	const stdin = window.razor.rt.stdin, push = stdin.push;

	window.razorTestPushes = [];
	stdin.push = (bytes) => {
		window.razorTestPushes.push(bytes.length);
		return push(bytes);
	};
	return true;
})()`;

/* animation frames the page gets in half a second */
const FRAMES = `new Promise((resolve) => {
	const t0 = performance.now();
	let n = 0;
	const tick = () => {
		n++;
		if (performance.now() - t0 < 500) {
			requestAnimationFrame(tick);
		} else {
			resolve(n);
		}
	};

	requestAnimationFrame(tick);
})`;

/* how late the worst of ten 20 ms timers is, in milliseconds */
const LATENESS = `(async () => {
	let worst = 0;

	for (let i = 0; i < 10; i++) {
		const t0 = performance.now();

		await new Promise((r) => setTimeout(r, 20));
		worst = Math.max(worst, performance.now() - t0 - 20);
	}
	return worst;
})()`;

/* what the page shows of the terminal: the rows as text, as the screen's own text () gives them */
const DOM_TEXT = `(() => {
	window.razor.term.flush();
	return [...document.querySelectorAll('.razor-term-screen .razor-term-row')].map((r) => r.textContent.replace(/ +$/, '')).join('\\n').replace(/\\n+$/, '');
})()`;

const STATE = `({
	state: document.documentElement.dataset.razorState,
	status: document.documentElement.dataset.razorStatus,
	rootState: document.getElementById('razor').dataset.razorState,
	label: document.querySelector('.razor-state').textContent,
	stopDisabled: document.querySelector('.razor-stop').disabled
})`;

const KEYBOARD = `(() => {
	window.razor.term.flush();
	return {
		enabled: window.razor.term.inputEnabled,
		fieldDisabled: document.querySelector('.razor-term-input').disabled,
		cursors: document.querySelectorAll('.razor-term-cursor').length,
		focused: document.activeElement === document.querySelector('.razor-term-input'),
		ring: document.querySelector('.razor-term').classList.contains('razor-term-focused')
	};
})()`;
//}}}
//{{{  helpers
/* the query that hands ARGS to the program of a page */
const query = (args, more = '') => '?' + args.map((a) => 'arg=' + encodeURIComponent(a)).join('&') + (more || '');

/*
 * The page for a program, written by the packer once per run: NAME is
 * the page's (and the program's) name, WASM the variant of the test
 * program, ARGS further arguments of razor-pack.mjs.
 */
const packedPages = new Map();

async function packed(ctx, name, wasm, args = []) {
	if (!packedPages.has(name)) {
		const dir = ctx.file('pages');
		const out = path.join(dir, name + '.html');
		let r;

		fs.mkdirSync(dir, { recursive: true });
		r = await ctx.runNode(ctx.packer, [ctx.wasm[wasm], '-o', out, '--title', name, ...args], { cwd: dir });
		assert.equal(r.status, 0, `razor-pack failed: ${r.stderr}`);
		packedPages.set(name, out);
	}
	return packedPages.get(name);
}

/* the files that pages embed */
function dataDir(ctx) {
	const dir = ctx.file('pages', 'data');

	fs.mkdirSync(path.join(dir, 'sub'), { recursive: true });
	fs.writeFileSync(path.join(dir, 'hello.txt'), 'hello from a file\nsecond line\n');
	fs.writeFileSync(path.join(dir, 'sub', 'deep.txt'), 'deep\n');
	return dir;
}

/*
 * Opens ADDRESS in a new tab, runs FN with the page and closes it.
 * Nothing may have gone wrong in the page meanwhile (an exception
 * nobody caught, console.error).
 */
async function withPage(ctx, address, fn, options = {}) {
	const browser = await ctx.browser();
	const page = await browser.page(address, { before: options.before });

	try {
		await fn(page);
		if (!options.errorsExpected) {
			assert.deepEqual(page.errors, [], 'something went wrong in the page');
		}
	} finally {
		await page.close();
	}
}

/* the plain test program in a page, with ARGS */
async function withProgram(ctx, args, fn, options = {}) {
	await withPage(ctx, ctx.fileUrl(await packed(ctx, 'fake', 'fake'), query(args, options.more)), fn, options);
}

/* the test program that uses the plug-in, with the plug-in */
async function withPlugin(ctx, args, fn, options = {}) {
	await withPage(ctx, ctx.fileUrl(await packed(ctx, 'fakeplug', 'fakeplug', ['--plugin', ctx.plugin]), query(args)), fn, options);
}

/* wait until the program has asked for a key and the page has caught up */
async function keyboardOn(page) {
	await page.waitFor('Boolean(window.razor && window.razor.rt) && window.razor.rt.stdin.active', { what: 'the program to ask for a key' });
}

/* the end of a program: STATE and STATUS as expected */
async function ends(page, state, status) {
	const end = await page.waitExit();

	assert.deepEqual([end.state, end.status], [state, status], `the terminal shows ${JSON.stringify(end.text)}`);
	return end;
}
//}}}

export default function register(add) {
	const test = (name, fn, options = {}) => add(name, fn, { needs: 'chrome', ...options });

	//{{{  the page and its program
	test('a packed page opened from a file runs its program: output, errors, the exit status', async (ctx) => {
		await withProgram(ctx, ['out:hello', 'err:oops', 'tty', 'argv', 'env:PWD', 'cwd', 'ctors', 'clocks', 'random', 'sleep:100', 'exit:3'], async (page) => {
			const shot = ctx.file('pages', 'shot.png');
			const end = await ends(page, 'exited', 3);
			let png;

			assert.equal(end.text, 'hello\noops\ntty 1 1 1\nargv0 fake\nenv PWD is not set\ncwd /\nconstructors ran 1 time(s)\nclocks ok\nrandom ok');
			assert.deepEqual(await page.evaluate(STATE), { state: 'exited', status: '3', rootState: 'exited', label: 'exited with status 3', stopDisabled: true });
			assert.equal(await page.evaluate('location.protocol'), 'file:');
			assert.equal(await page.evaluate('document.title'), 'fake');
			assert.equal(await page.evaluate('document.querySelector(".razor-name").textContent'), 'fake');
			/* the page is all there is: it fetched nothing */
			assert.equal(await page.evaluate('performance.getEntriesByType("resource").length'), 0);
			assert.equal(await page.evaluate('window.razor.status'), 3);
			assert.equal(await page.evaluate('window.razor.done'), 3);
			assert.equal(await page.evaluate(DOM_TEXT), end.text);
			await page.screenshot(shot);
			png = fs.readFileSync(shot);
			assert.ok(png.length > 5000 && png.subarray(1, 4).toString() === 'PNG', 'the screenshot is not a picture');
		});
	});
	test('arguments and settings from the packer and from the address of the page', async (ctx) => {
		const file = await packed(ctx, 'settings', 'fake', ['--title', 'A <title> & more', '--arg', 'out:packed', '--arg', 'env:GREETING', '--env', 'GREETING=hi <there>', '--cols', '60', '--rows', '10']);

		await withPage(ctx, ctx.fileUrl(file, query(['out:from the address', 'out:h\u00e9llo w\u00f6rld', 'exit:4'])), async (page) => {
			const end = await ends(page, 'exited', 4);

			assert.equal(end.text, 'packed\nenv GREETING=hi <there>\nfrom the address\nh\u00e9llo w\u00f6rld');
			assert.equal(await page.evaluate('document.title'), 'A <title> & more');
			assert.deepEqual(await page.evaluate('[window.razor.term.screen.cols, window.razor.term.screen.rows, document.querySelectorAll(".razor-term-screen .razor-term-row").length]'), [60, 10, 10]);
		});
		await withPage(ctx, ctx.fileUrl(file, '?cols=40&rows=5&arg=exit:0'), async (page) => {
			await ends(page, 'exited', 0);
			assert.deepEqual(await page.evaluate('[window.razor.term.screen.cols, window.razor.term.screen.rows, document.querySelectorAll(".razor-term-screen .razor-term-row").length]'), [40, 5, 5]);
			/* the size can change later, too */
			assert.deepEqual(await page.evaluate('(window.razor.term.resize(30, 8), window.razor.term.flush(), [window.razor.term.screen.cols, document.querySelectorAll(".razor-term-screen .razor-term-row").length, window.razor.text()])'), [30, 8, 'packed\nenv GREETING=hi <there>']);
		});
	});
	test('a size in the address that is not a whole number from 2 to 1000 is ignored, and the terminal says so', async (ctx) => {
		const file = await packed(ctx, 'settings', 'fake', ['--title', 'A <title> & more', '--arg', 'out:packed', '--arg', 'env:GREETING', '--env', 'GREETING=hi <there>', '--cols', '60', '--rows', '10']);
		const note = (setting) => `razor: ?${setting}: not a size from 2 to 1000, ignored`;

		for (const [more, size, notes] of [
			['&cols=-1', [60, 10], ['cols=-1']],
			['&cols=1.5', [60, 10], ['cols=1.5']],
			['&rows=-3', [60, 10], ['rows=-3']],
			['&cols=100000&rows=100000', [60, 10], ['cols=100000', 'rows=100000']],
			['&cols=1&rows=0', [60, 10], ['cols=1', 'rows=0']],
			['&cols=1001&rows=7', [60, 7], ['cols=1001']],
			['&cols=1000&rows=2', [1000, 2], []]
		]) {
			await withPage(ctx, ctx.fileUrl(file, query(['exit:0'], more)), async (page) => {
				const end = await ends(page, 'exited', 0);

				assert.equal(end.text, [...notes.map(note), 'packed', 'env GREETING=hi <there>'].join('\n'), more);
				assert.deepEqual(await page.evaluate('[window.razor.term.screen.cols, window.razor.term.screen.rows, document.querySelectorAll(".razor-term-screen .razor-term-row").length]'), [...size, size[1]], more);
			});
		}
	});
	test('a module too large to be compiled in one go loads', async (ctx) => {
		const file = await packed(ctx, 'fakebig', 'fakebig');

		assert.ok(fs.statSync(ctx.wasm.fakebig).size > 9 << 20);
		await withPage(ctx, ctx.fileUrl(file, query(['bulk', 'exit:2'])), async (page) => {
			const end = await ends(page, 'exited', 2);

			assert.equal(end.text, 'bulk 3 in 9 MiB');
		});
	});
	test('a module for another version of the host interface: the page says so', async (ctx) => {
		await withPage(ctx, ctx.fileUrl(await packed(ctx, 'fakeabi', 'fakeabi', ['--cols', '120']), query(['out:never'])), async (page) => {
			const end = await ends(page, 'failed', 126);

			assert.equal(end.text, 'razor: fakeabi: it was built for version 99 of the Razor host interface; this host knows version 1');
			assert.deepEqual(await page.evaluate(STATE), { state: 'failed', status: '126', rootState: 'failed', label: 'cannot run this program', stopDisabled: true });
		});
	});
	//}}}
	//{{{  the end of the program
	test('a trap: razor: fatal: <message> in the terminal, state failed, status 134', async (ctx) => {
		await withProgram(ctx, ['out:before', 'trap', 'out:after'], async (page) => {
			const end = await ends(page, 'failed', 134);

			assert.equal(end.text, 'before\nrazor: fatal: unreachable');
			assert.deepEqual(await page.evaluate(STATE), { state: 'failed', status: '134', rootState: 'failed', label: 'failed (status 134)', stopDisabled: true });
			assert.equal(await page.evaluate('window.razor.rt.fatal'), true);
		});
		await withProgram(ctx, ['raw:unfinished', 'overflow'], async (page) => {
			const end = await ends(page, 'failed', 134);

			assert.match(end.text, /^unfinished\nrazor: fatal: .*stack/);
		});
		await withProgram(ctx, ['wild'], async (page) => {
			const end = await ends(page, 'failed', 134);

			assert.match(end.text, /^razor: fatal: memory access out of bounds/);
		});
	});
	test('exit from the boot, from an event that a DOM method delivers at once, and by falling off the end', async (ctx) => {
		await withProgram(ctx, ['out:falls off the end'], async (page) => {
			assert.equal((await ends(page, 'exited', 0)).text, 'falls off the end');
		});
		/*
		 * The exception that ends the program is thrown inside a listener
		 * here, which the browser would report as an error of the page:
		 * the page keeps it from doing so, and the program ends.
		 */
		await withPlugin(ctx, ['exit-in-event:7', 'element:Press', 'click:1', 'out:never'], async (page) => {
			assert.equal((await ends(page, 'exited', 7)).text, 'element 1\nexit from razor_event');
		});
		await withPlugin(ctx, ['exit-in-event:7', 'element:Press', 'say:waiting', 'wait:512'], async (page) => {
			await page.waitText('waiting');
			await page.clickOn('.razor-test-button');
			assert.equal((await ends(page, 'exited', 7)).text, 'element 1\nwaiting\nexit from razor_event');
		});
	});
	test('a listener that stops the program while the program has the page run it: status 0, no error of the page', async (ctx) => {
		const plugin = ctx.file('stopper-plugin.js');

		/* a plug-in whose function clicks a button of its own, and the button's listener stops the program */
		fs.writeFileSync(plugin, `const Stopper = (rt) => ({
	name: 'stopper',
	imports: {
		test_add(a, b) {
			const button = rt.host.document.createElement('button');

			button.addEventListener('click', () => rt.host.window.razor.stop());
			rt.host.stage.append(button);
			button.click();
			return a + b;
		}
	}
});

export default Stopper;
`);
		await withPage(ctx, ctx.fileUrl(await packed(ctx, 'stopper', 'fakeplug', ['--plugin', plugin]), query(['say:ready', 'add:1:2', 'say:never'])), async (page) => {
			assert.equal((await ends(page, 'exited', 0)).text, 'ready');
			assert.equal((await page.evaluate(STATE)).label, 'stopped');
			/* nothing of the program runs after the stop */
			await sleep(300);
			assert.equal(await page.text(true), 'ready');
		});
	});
	test('while a program computes the page stays alive, and the Stop button ends the program', async (ctx) => {
		await withProgram(ctx, ['say:ready', 'spin'], async (page) => {
			let report = '';

			await page.waitText('ready');
			assert.deepEqual(await page.evaluate(STATE), { state: 'running', rootState: 'running', label: 'running', stopDisabled: false });
			/* one measurement in three has to be good: this machine may be busy with other work as well */
			for (let attempt = 0; attempt < 3 && report !== 'good'; attempt++) {
				const before = await page.evaluate('window.razor.rt.stats.runs');
				const frames = await page.evaluate(FRAMES);
				const lateness = await page.evaluate(LATENESS);
				/* the program did compute meanwhile: slices of 10 ms, one after the other */
				const runs = await page.evaluate('window.razor.rt.stats.runs') - before;

				report = frames >= 15 && lateness < 60 && runs >= 30 ? 'good' : `${frames} animation frames in half a second (15 would do), a timer ${Math.round(lateness)} ms late (below 60 would do), ${runs} slices meanwhile (30 would do)`;
			}
			assert.equal(report, 'good');
			/* a click of the mouse, as a user's */
			await page.clickOn('.razor-stop');
			await ends(page, 'exited', 0);
			assert.deepEqual(await page.evaluate(STATE), { state: 'exited', status: '0', rootState: 'exited', label: 'stopped', stopDisabled: true });
			assert.equal(await page.evaluate('window.razor.rt.dead'), true);
		});
	});
	test('a program that is stopped while it sleeps: its timer goes with it', async (ctx) => {
		await withProgram(ctx, ['say:ready', 'sleep:400', 'say:never'], async (page) => {
			let runs;

			await page.waitText('ready');
			await page.evaluate('window.razor.stop()');
			await ends(page, 'exited', 0);
			runs = await page.evaluate('window.razor.rt.stats.runs');
			await sleep(600);
			assert.equal(await page.evaluate('window.razor.rt.stats.runs'), runs);
			assert.equal(await page.text(), 'ready');
		});
	});
	//}}}
	//{{{  time
	test('a sleeping program wakes on time; sleeps shorter than a timer can time are still right', async (ctx) => {
		/*
		 * Never too short; and on time (which a machine that is busy with
		 * other work can spoil) in one attempt of three.  What is measured
		 * is how far the worst of the three times is over its limit.
		 */
		await notLate(0, async () => {
			let late = 0;

			await withProgram(ctx, ['stamp', 'sleep:200', 'stamp:10', 'stamp', ...new Array(20).fill('sleep:1'), 'stamp', 'stamp', 'busy:80', 'stamp:10'], async (page) => {
				const end = await ends(page, 'exited', 0);
				const times = [...end.text.matchAll(/elapsed (\d+) ms/g)].map((m) => Number(m[1]));

				/* the second stamp of each pair measures; the first of the next pair gives the time in between */
				assert.equal(times.length, 5, end.text);
				assert.ok(times[0] >= 200, `sleep:200 took ${times[0]} ms`);
				assert.ok(times[2] >= 20, `twenty sleeps of 1 ms took ${times[2]} ms`);
				assert.ok(times[4] >= 80, `busy:80 took ${times[4]} ms`);
				late = Math.max(times[0] - 260, times[2] - 60, times[4] - 140, 0);
			});
			return late;
		});
	});
	test('between slices: a message when the tab is visible, a timer when it is hidden', async (ctx) => {
		await withProgram(ctx, ['wait:256', 'busy:300', 'say:middle', 'wait:256', 'busy:300', 'exit:0'], async (page) => {
			let before, after;

			await page.waitFor('Boolean(window.razor && window.razor.rt) && window.razor.rt.waiting() === 256', { what: 'the program to wait' });
			before = await page.evaluate(COUNT);
			await page.evaluate('window.razor.rt.event(256)');
			await page.waitText('middle');
			await page.waitFor('window.razor.rt.waiting() === 256', { what: 'the program to wait again' });
			after = await page.evaluate(COUNT);
			assert.ok(after.runs - before.runs >= 10, `${after.runs - before.runs} slices`);
			assert.ok(after.posts - before.posts >= after.runs - before.runs - 1, `${after.posts - before.posts} messages for ${after.runs - before.runs} slices`);
			assert.equal(after.zeroTimeouts - before.zeroTimeouts, 0, 'a timer without delay was used in a visible tab');
			assert.equal(after.microtasks - before.microtasks, 0);
			assert.equal(after.yields - before.yields, 0);

			await page.evaluate('window.razorTestHidden = true');
			before = await page.evaluate(COUNT);
			await page.evaluate('window.razor.rt.event(256)');
			await ends(page, 'exited', 0);
			after = await page.evaluate(COUNT);
			assert.ok(after.runs - before.runs >= 10, `${after.runs - before.runs} slices`);
			assert.ok(after.zeroTimeouts - before.zeroTimeouts >= after.runs - before.runs - 1, `${after.zeroTimeouts - before.zeroTimeouts} timers for ${after.runs - before.runs} slices`);
			assert.equal(after.posts - before.posts, 0, 'a message was used in a hidden tab');
		}, { before: COUNTERS });
	});
	test('a program that sleeps or waits for a key leaves the processor alone', async (ctx) => {
		await withProgram(ctx, ['say:ready', 'sleep:1500', 'say:slept', 'keys:1', 'exit:0'], async (page) => {
			const task = async () => {
				const { metrics } = await page.send('Performance.getMetrics');

				return metrics.find((m) => m.name === 'TaskDuration').value;
			};
			let before, after, busy;

			await page.send('Performance.enable');
			await page.waitText('ready');
			/* let the drawing of the line settle */
			await sleep(350);
			before = await page.evaluate(COUNT);
			busy = await task();
			await sleep(600);
			busy = await task() - busy;
			after = await page.evaluate(COUNT);
			assert.deepEqual(after, before, 'the page did something while its program slept');
			assert.ok(busy < 0.05, `the page was busy for ${Math.round(busy * 1000)} ms of 600 while its program slept`);

			await page.waitText('slept');
			await keyboardOn(page);
			await sleep(350);
			before = await page.evaluate(COUNT);
			busy = await task();
			await sleep(600);
			busy = await task() - busy;
			after = await page.evaluate(COUNT);
			assert.deepEqual(after, before, 'the page did something while its program waited for a key');
			assert.ok(busy < 0.05, `the page was busy for ${Math.round(busy * 1000)} ms of 600 while its program waited for a key`);
			await page.key('q');
			assert.equal((await ends(page, 'exited', 0)).text, 'ready\nslept\nkey 113');
		}, { before: COUNTERS });
	});
	//}}}
	//{{{  the keyboard
	test('the keyboard belongs to the page until the program asks for a key, and again when it has ended', async (ctx) => {
		await withProgram(ctx, ['say:ready', 'wait:256', 'say:asking', 'keys:2', 'say:done', 'wait:256', 'exit:0'], async (page) => {
			await page.waitText('ready');
			await page.evaluate(WATCH_KEYS);
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: false, fieldDisabled: true, cursors: 0, focused: false, ring: false });
			await page.key('x');
			await page.key('Enter');
			await page.clickOn('.razor-term');
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: false, fieldDisabled: true, cursors: 0, focused: false, ring: false });
			assert.equal(await page.evaluate('window.razor.rt.stdin.size'), 0);

			await page.evaluate('window.razor.rt.event(256)');
			await page.waitText('asking');
			await keyboardOn(page);
			/* the terminal took the keyboard by itself, because nothing else in the page had it */
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: true, fieldDisabled: false, cursors: 1, focused: true, ring: true });
			/* switched off, the terminal gives the keyboard back in the same moment, not when the page is next drawn */
			assert.equal(await page.evaluate(`(() => {
				const term = window.razor.term, field = document.querySelector('.razor-term-input');
				let given;

				term.setInputEnabled(false);
				given = document.activeElement === document.body;
				term.setInputEnabled(true);
				term.focus();
				return given && document.activeElement === field;
			})()`), true);
			await page.key('a');
			await page.key('Enter');
			await page.waitText('done');
			assert.equal(await page.text(), 'ready\nwoke 256\nasking\nkey 97\nkey 10\ndone');

			await page.evaluate('window.razor.rt.event(256)');
			await ends(page, 'exited', 0);
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: false, fieldDisabled: true, cursors: 0, focused: false, ring: false });
			await page.key('z');
			assert.deepEqual(await page.evaluate('window.razorTestKeys'), [['x', false], ['Enter', false], ['a', true], ['Enter', true], ['z', false]]);
		});
	});
	test('keys: no echo, Enter 10, Backspace 127, arrows as three bytes in one piece, control codes, UTF-8', async (ctx) => {
		await withProgram(ctx, ['keys:20', 'exit:0'], async (page) => {
			await keyboardOn(page);
			await page.evaluate(WATCH_KEYS);
			await page.evaluate(WATCH_PUSHES);
			await page.key('a');
			await page.key('Enter');
			await page.key('Backspace');
			await page.key('ArrowUp');
			await page.key('ArrowDown');
			await page.key('ArrowRight');
			await page.key('ArrowLeft');
			await page.key('a', { ctrl: true });
			await page.key('Tab');
			await page.key('Escape');
			/* not the terminal's: they do in the page what they always do */
			await page.key('F2');
			await page.key('a', { meta: true });
			await page.key('\u00e9');
			/* nothing but the keys' own bytes arrives: there is no echo */
			assert.equal((await ends(page, 'exited', 0)).text, [97, 10, 127, 27, 91, 65, 27, 91, 66, 27, 91, 67, 27, 91, 68, 1, 9, 27, 195, 169].map((b) => 'key ' + b).join('\n'));
			assert.deepEqual(await page.evaluate('window.razorTestKeys'), [
				['a', true], ['Enter', true], ['Backspace', true], ['ArrowUp', true], ['ArrowDown', true], ['ArrowRight', true], ['ArrowLeft', true],
				['C-a', true], ['Tab', true], ['Escape', true], ['F2', false], ['a', false], ['\u00e9', true]
			]);
			assert.deepEqual(await page.evaluate('window.razorTestPushes'), [1, 1, 1, 3, 3, 3, 3, 1, 1, 1, 2]);
		});
	});
	test('the interrupt key stops the program; the suspend key is not delivered', async (ctx) => {
		await withProgram(ctx, ['keys:5', 'say:never'], async (page) => {
			await keyboardOn(page);
			await page.key('z', { ctrl: true });
			await page.key('b');
			await page.waitText('key 98');
			await page.key('c', { ctrl: true });
			assert.equal((await ends(page, 'exited', 0)).text, 'key 98');
			assert.equal(await page.evaluate('document.querySelector(".razor-state").textContent'), 'stopped');
		});
		await withProgram(ctx, ['keys:5', 'say:never'], async (page) => {
			await keyboardOn(page);
			await page.key('\\', { ctrl: true });
			assert.equal((await ends(page, 'exited', 0)).text, '');
		});
	});
	test('pasted text and text from an input method arrive as keys, a line end as one Enter', async (ctx) => {
		await withProgram(ctx, ['keys:9', 'exit:0'], async (page) => {
			await keyboardOn(page);
			await page.evaluate(`(() => {
				const data = new DataTransfer();

				data.setData('text/plain', 'a\\r\\nb\\rc\\n');
				return document.querySelector('.razor-term-input').dispatchEvent(new ClipboardEvent('paste', { clipboardData: data, bubbles: true, cancelable: true }));
			})()`);
			await page.waitText('key 10\nkey 99\nkey 10');
			await page.send('Input.insertText', { text: '\u00fcx' });
			assert.equal((await ends(page, 'exited', 0)).text, [97, 10, 98, 10, 99, 10, 195, 188, 120].map((b) => 'key ' + b).join('\n'));
			assert.equal(await page.evaluate('document.querySelector(".razor-term-input").value'), '');
		});
	});
	test('the keyboard follows the focus: Shift-Tab and a click elsewhere leave the terminal, a click on it returns', async (ctx) => {
		await withProgram(ctx, ['keys:2', 'exit:0'], async (page) => {
			await keyboardOn(page);
			await page.evaluate(WATCH_KEYS);
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: true, fieldDisabled: false, cursors: 1, focused: true, ring: true });
			await page.key('Tab', { shift: true });
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: true, fieldDisabled: false, cursors: 1, focused: false, ring: false });
			assert.equal(await page.evaluate('document.activeElement.className'), 'razor-stop');
			await page.key('x');
			await page.clickOn('.razor-term');
			assert.deepEqual(await page.evaluate(KEYBOARD), { enabled: true, fieldDisabled: false, cursors: 1, focused: true, ring: true });
			await page.key('y');
			await page.waitText('key 121');
			await page.clickOn('.razor-name');
			assert.equal((await page.evaluate(KEYBOARD)).focused, false);
			await page.key('x');
			await page.clickOn('.razor-term');
			await page.key('z');
			assert.equal((await ends(page, 'exited', 0)).text, 'key 121\nkey 122');
			assert.deepEqual(await page.evaluate('window.razorTestKeys'), [['S-Tab', false], ['x', false], ['y', true], ['x', false], ['z', true]]);
		});
	});
	test('C code that reads without asking sees end of input, with one line that says why', async (ctx) => {
		await withProgram(ctx, ['gets', 'gets', 'out:goes on', 'exit:0'], async (page) => {
			const end = await ends(page, 'exited', 0);

			assert.equal(end.text, 'razor: this host cannot wait inside a read of standard input: the read sees end of input\ngets: end of input\ngets: end of input\ngoes on');
			/* that is not a use of the keyboard */
			assert.equal(await page.evaluate('window.razor.rt.stdin.active'), false);
		}, { more: '&cols=120' });
	});
	//}}}
	//{{{  the terminal on the page
	test('the page shows what the screen holds: text, colours, the cursor where the program put it', async (ctx) => {
		const colour = (selector) => `getComputedStyle(document.querySelector(${JSON.stringify(selector)}))`;

		await withProgram(ctx, ['raw:\\e[31mred\\e[0m plain \\e[1;44mbold on blue\\e[0m \\e[7minverse\\e[0m\\n', 'raw:second\\r\\nthird\\e[5;10H', 'keys:1', 'raw:\\e[2J\\e[Hcleared', 'raw:\\e[?25l', 'keys:1', 'exit:0'], async (page) => {
			await keyboardOn(page);
			assert.equal(await page.evaluate(DOM_TEXT), 'red plain bold on blue inverse\nsecond\nthird');
			assert.equal(await page.evaluate(DOM_TEXT), await page.text());
			assert.equal(await page.evaluate('document.querySelector(".razor-term-row .rt-f1").textContent'), 'red');
			assert.equal(await page.evaluate(`${colour('.razor-term-row .rt-f1')}.color`), 'rgb(211, 74, 67)');
			assert.equal(await page.evaluate('document.querySelector(".razor-term-row .rt-b4").textContent'), 'bold on blue');
			assert.equal(await page.evaluate(`${colour('.razor-term-row .rt-b4')}.backgroundColor`), 'rgb(63, 127, 214)');
			assert.equal(await page.evaluate('document.querySelector(".razor-term-row .rt-b4").classList.contains("rt-bold")'), true);
			assert.equal(await page.evaluate('document.querySelector(".razor-term-row .rt-bi").textContent'), 'inverse');
			/* the cursor: row 5, column 10, counted from 1 */
			assert.deepEqual(await page.evaluate(`(() => {
				const rows = [...document.querySelectorAll('.razor-term-screen .razor-term-row')];
				const cursor = document.querySelector('.razor-term-cursor'), row = cursor.parentNode;
				const range = document.createRange();

				range.setStart(row, 0);
				range.setEndBefore(cursor);
				return [rows.indexOf(row), range.toString().length, cursor.textContent];
			})()`), [4, 9, ' ']);
			await page.key('n');
			await page.waitFor('window.razor.term.screen.cursorVisible === false', { what: 'the program to hide the cursor' });
			assert.equal(await page.evaluate(DOM_TEXT), 'cleared');
			/* the program switched its cursor off */
			assert.equal((await page.evaluate(KEYBOARD)).cursors, 0);
			await page.key('n');
			await ends(page, 'exited', 0);
		});
	});
	test('much output: the lines that scrolled off are kept up to a limit, PageUp looks at them', async (ctx) => {
		const line = (n) => `${String(n).padStart(8, '0')} abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ01`;
		const scroll = '(() => { const t = document.querySelector(".razor-term"); return [Math.round(t.scrollTop), Math.round(t.scrollHeight - t.clientHeight)]; })()';

		await withProgram(ctx, ['big:256', 'keys:1', 'exit:0'], async (page) => {
			let all, at, bottom;

			await keyboardOn(page);
			await page.evaluate(WATCH_KEYS);
			all = (await page.text(true)).split('\n');
			/* 4096 lines were written: 24 are on the screen above the cursor's line, 1000 are kept */
			assert.equal(all.length, 1024);
			assert.equal(all[0], line(3072));
			assert.equal(all[1023], line(4095));
			assert.deepEqual(await page.evaluate('(window.razor.term.flush(), [document.querySelector(".razor-term-back").childElementCount, document.querySelector(".razor-term-back").firstChild.textContent.trimEnd(), document.querySelector(".razor-term-back").lastChild.textContent.trimEnd()])'), [1000, line(3072), line(4071)]);
			[at, bottom] = await page.evaluate(scroll);
			assert.ok(bottom > 10000 && at >= bottom - 4, `the terminal shows its end: ${at} of ${bottom}`);
			await page.key('PageUp');
			await page.key('PageUp');
			[at] = await page.evaluate(scroll);
			assert.ok(at < bottom - 400, `PageUp scrolled back: ${at} of ${bottom}`);
			await page.key('PageDown');
			assert.ok((await page.evaluate(scroll))[0] > at);
			/* a key for the program brings the end back into view */
			await page.key('q');
			await ends(page, 'exited', 0);
			[at, bottom] = await page.evaluate(scroll);
			assert.ok(at >= bottom - 4, `after a key the terminal shows its end: ${at} of ${bottom}`);
			assert.deepEqual(await page.evaluate('window.razorTestKeys'), [['PageUp', true], ['PageUp', true], ['PageDown', true], ['q', true]]);
			assert.ok((await page.text(true)).endsWith(line(4095) + '\nkey 113'));
		});
	});
	test('output in pieces: UTF-8 across writes, and what is half received when the program ends', async (ctx) => {
		await withProgram(ctx, ['raw:h\\xc3', 'raw:\\xa9llo \\xe2\\x82', 'raw:\\xac\\n', 'raw:x\\e[3', 'raw:1my\\e[0m\\n', 'raw:end\\xc3', 'exit:0'], async (page) => {
			const end = await ends(page, 'exited', 0);

			assert.equal(end.text, 'h\u00e9llo \u20ac\nxy\nend\ufffd');
			assert.equal(await page.evaluate('document.querySelector(".razor-term-row .rt-f1").textContent'), 'y');
		});
		await withProgram(ctx, ['raw:kept\\e[3', 'exit:0'], async (page) => {
			assert.equal((await ends(page, 'exited', 0)).text, 'kept');
		});
	});
	test('memory that grows while the program runs', async (ctx) => {
		await withProgram(ctx, ['grow:48', 'out:after', 'exit:0'], async (page) => {
			assert.equal((await ends(page, 'exited', 0)).text, 'text above the old end of the memory\nafter');
		});
	});
	//}}}
	//{{{  plug-ins, files
	test('a plug-in in the page: capabilities, an element next to the terminal, events from the page', async (ctx) => {
		await withPlugin(ctx, ['caps', 'add:2:40', 'upper:h\u00e9llo', 'sum', 'element:Press me', 'click:1', 'wait:256', 'say:waiting', 'wait:256', 'events', 'later:512:50', 'wait:512', 'exit:5'], async (page) => {
			await page.waitText('waiting');
			assert.equal(await page.text(), 'caps 1\nadd 42\nupper 6 "H\u00c9LLO"\nsum 49998 half 2.5\nelement 1\nclick: 1 nested event call(s), 1 click(s) seen\nwoke 256\nwaiting');
			assert.deepEqual(await page.evaluate('[...document.querySelectorAll(".razor-stage > *")].map((e) => [e.tagName, e.className, e.textContent])'), [['BUTTON', 'razor-test-button', 'Press me']]);
			assert.deepEqual(await page.evaluate('window.razor.rt.plugins'), ['test']);
			await page.waitFor('window.razor.rt.waiting() === 256');
			/* a click of the mouse wakes the program */
			await page.clickOn('.razor-test-button');
			assert.equal((await ends(page, 'exited', 5)).text.split('\n').slice(8).join('\n'), 'woke 256\nevents 2 nested 1 reentered 0\nwoke 512');
		});
	});
	test('a function of the razor module that nothing provides: a message and status 1 when it is called', async (ctx) => {
		const file = await packed(ctx, 'fakeplug-bare', 'fakeplug');

		await withPage(ctx, ctx.fileUrl(file, query(['caps', 'out:before', 'missing', 'out:after'])), async (page) => {
			assert.equal((await ends(page, 'exited', 1)).text, 'caps 0\nbefore\nrazor: razor.test_missing is not available in this host');
		});
		await withPlugin(ctx, ['throw'], async (page) => {
			assert.equal((await ends(page, 'failed', 134)).text, 'razor: fatal: thrown by the test plug-in');
		});
	});
	test('embedded files: the program reads them under /, and nothing can be written', async (ctx) => {
		const data = dataDir(ctx);
		const file = await packed(ctx, 'files', 'fake', ['--embed', 'data', '--embed', `top.txt=${path.join(data, 'hello.txt')}`]);

		await withPage(ctx, ctx.fileUrl(file, query(['read:/data/hello.txt', 'read:top.txt', 'size:/data/hello.txt', 'tail:/data/hello.txt:12', 'ls:/', 'ls:/data', 'size:/data', 'read:/data/sub/../sub/deep.txt',
			'read:/nosuch.txt', 'write:/top.txt:x', 'write:/new.txt:x', 'remove:/top.txt', 'exit:0'])), async (page) => {
			assert.deepEqual((await ends(page, 'exited', 0)).text.split('\n'), [
				'read /data/hello.txt: "hello from a file"',
				'read /data/hello.txt: "second line"',
				'read top.txt: "hello from a file"',
				'read top.txt: "second line"',
				'size /data/hello.txt: 30 file',
				'tail /data/hello.txt: "second line" at 30',
				'ls /: data/ top.txt',
				'ls /data: hello.txt sub/',
				'size /data: 0 directory',
				'read /data/sub/../sub/deep.txt: "deep"',
				'read /nosuch.txt: No such file or directory',
				'write /top.txt: Read-only file system',
				'write /new.txt: Read-only file system',
				'remove /top.txt: Read-only file system'
			]);
		});
	});
	test('a page without embedded files: an empty read-only file system', async (ctx) => {
		await withProgram(ctx, ['read:/nosuch.txt', 'write:/new.txt:x', 'ls:/', 'size:/', 'exit:0'], async (page) => {
			assert.deepEqual((await ends(page, 'exited', 0)).text.split('\n'), ['read /nosuch.txt: No such file or directory', 'write /new.txt: Read-only file system', 'ls /:', 'size /: 0 directory']);
		});
	});
	//}}}
	//{{{  the page that is not packed
	test('the template itself, opened from a file, says that it needs http', async (ctx) => {
		await withPage(ctx, ctx.fileUrl(path.join(ctx.host, 'razor.html'), '?wasm=fake.wasm'), async (page) => {
			await page.waitFor('document.documentElement.dataset.razorState === "failed"');
			assert.match(await page.evaluate('document.getElementById("razor").textContent'), /only allow over http or https.*razor-serve\.mjs.*razor-pack\.mjs/);
		}, { errorsExpected: true });
	});
	test('the template served by razor-serve.mjs: the program, plug-ins and files come over http', async (ctx) => {
		const dir = ctx.file('served');
		let server, port;

		fs.rmSync(dir, { recursive: true, force: true });
		fs.mkdirSync(path.join(dir, 'data'), { recursive: true });
		fs.copyFileSync(ctx.wasm.fakeplug, path.join(dir, 'fakeplug.wasm'));
		fs.writeFileSync(path.join(dir, 'data', 'hello.txt'), 'hello over http\n');
		server = ctx.start(ctx.node, [ctx.server, '--port', '0', '--plugin', ctx.plugin, dir], { stdin: 'ignore' });
		await server.waitOut('razor-serve: open ');
		port = Number(/open http:\/\/127\.0\.0\.1:(\d+)\//.exec(server.out())[1]);
		await withPage(ctx, `http://127.0.0.1:${port}/razor/razor.html${query(['caps', 'add:1:2', 'read:/data/hello.txt', 'element:Over http', 'exit:6'], '&wasm=/fakeplug.wasm&file=/data/hello.txt&cols=50')}`, async (page) => {
			assert.equal((await ends(page, 'exited', 6)).text, 'caps 1\nadd 3\nread /data/hello.txt: "hello over http"\nelement 1');
			assert.equal(await page.evaluate('document.title'), 'fakeplug');
			assert.equal(await page.evaluate('window.razor.term.screen.cols'), 50);
			assert.equal(await page.evaluate('document.querySelector(".razor-stage .razor-test-button").textContent'), 'Over http');
		});
		await withPage(ctx, `http://127.0.0.1:${port}/razor/razor.html?wasm=/nosuch.wasm`, async (page) => {
			const end = await ends(page, 'failed', 126);

			assert.equal(end.text, 'razor: nosuch: /nosuch.wasm: HTTP status 404');
		}, { errorsExpected: true });
		await withPage(ctx, `http://127.0.0.1:${port}/razor/razor.html`, async (page) => {
			await page.waitFor('document.getElementById("razor").textContent.includes("razor.html?wasm=PROG.wasm")');
		});
		server.child.kill('SIGTERM');
		assert.equal((await server.done).status, 0);
	});
	test('the template served by razor-serve.mjs loads nothing from elsewhere: another server, data:, blob:, javascript:', async (ctx) => {
		const dir = ctx.file('served-own');
		const plugin = fs.readFileSync(ctx.plugin, 'utf8');
		/* a server elsewhere that would hand out all of it, to any page */
		const asked = [];
		const other = http.createServer((request, response) => {
			const body = request.url.endsWith('.wasm') ? fs.readFileSync(ctx.wasm.fakeplug) : request.url.endsWith('.js') ? plugin : 'from elsewhere\n';

			asked.push(request.url);
			response.writeHead(200, { 'Content-Type': request.url.endsWith('.wasm') ? 'application/wasm' : 'text/javascript', 'Access-Control-Allow-Origin': '*' });
			response.end(body);
		});
		let server, port, elsewhere, r;

		fs.rmSync(dir, { recursive: true, force: true });
		fs.mkdirSync(path.join(dir, 'p'), { recursive: true });
		fs.copyFileSync(ctx.wasm.fakeplug, path.join(dir, 'fakeplug.wasm'));
		fs.copyFileSync(ctx.plugin, path.join(dir, 'p', 'razor-plugin-test.js'));
		await new Promise((resolve) => other.listen(0, '127.0.0.1', resolve));
		elsewhere = `http://127.0.0.1:${other.address().port}`;
		server = ctx.start(ctx.node, [ctx.server, '--port', '0', dir], { stdin: 'ignore' });
		try {
			await server.waitOut('razor-serve: open ');
			port = Number(/open http:\/\/127\.0\.0\.1:(\d+)\//.exec(server.out())[1]);
			for (const [name, address] of [
				['plugin', `${elsewhere}/p.js`],
				['plugin', `//127.0.0.1:${other.address().port}/p.js`],
				['plugin', 'data:text/javascript;base64,' + Buffer.from('const P = () => ({ name: "p", imports: {} });\ndocument.title = "taken";\n\nexport default P;\n').toString('base64')],
				['plugin', `blob:http://127.0.0.1:${port}/00000000-0000-4000-8000-000000000000`],
				['plugin', 'javascript:void 0'],
				['wasm', `${elsewhere}/x.wasm`],
				['file', `${elsewhere}/f.txt`]
			]) {
				const more = (name === 'wasm' ? '' : '&wasm=/fakeplug.wasm') + `&${name}=${encodeURIComponent(address)}`;

				await withPage(ctx, `http://127.0.0.1:${port}/razor/razor.html${query(['caps', 'exit:0'], more)}`, async (page) => {
					const end = await ends(page, 'failed', null);

					assert.equal(end.text, `razor: ${address}: not on the server of this page, which loads nothing from elsewhere`);
					assert.equal(await page.evaluate('document.title'), 'Razor');
				});
			}
			assert.deepEqual(asked, [], 'the server elsewhere was asked');
			/* a plug-in on the page's own server, named in the address, relative or not */
			for (const address of ['/p/razor-plugin-test.js', `http://127.0.0.1:${port}/p/razor-plugin-test.js`, '../p/razor-plugin-test.js']) {
				await withPage(ctx, `http://127.0.0.1:${port}/razor/razor.html${query(['caps', 'add:1:2', 'exit:5'], '&wasm=/fakeplug.wasm&plugin=' + encodeURIComponent(address))}`, async (page) => {
					assert.equal((await ends(page, 'exited', 5)).text, 'caps 1\nadd 3');
				});
			}
			/* cdp.mjs as a program reads the reason that such a page shows in place of the terminal */
			r = await ctx.runNode(path.join(ctx.tests, 'cdp.mjs'), [
				'--chrome', ctx.chrome, '--profile', ctx.file('chrome-profile-refused'), '--timeout', '20',
				`http://127.0.0.1:${port}/razor/razor.html?wasm=${encodeURIComponent('//127.0.0.1:1/x.wasm')}`, '--wait-exit', 'any', '--expect', 'not on the server', '--print'
			]);
			assert.deepEqual([r.status, r.stdout, r.stderr], [0, 'razor: //127.0.0.1:1/x.wasm: not on the server of this page, which loads nothing from elsewhere\n', '']);
		} finally {
			server.child.kill('SIGTERM');
			other.close();
			fs.rmSync(ctx.file('chrome-profile-refused'), { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
		}
		assert.equal((await server.done).status, 0);
	}, { timeout: 60000 });
	test('a page of its own whose program cannot even be started says why, and its state is failed', async (ctx) => {
		const dir = ctx.file('served-boot');
		let server, port;

		fs.rmSync(dir, { recursive: true, force: true });
		fs.mkdirSync(dir, { recursive: true });
		fs.copyFileSync(ctx.wasm.fake, path.join(dir, 'fake.wasm'));
		/* boot () with a configuration that is not JSON, or with a terminal that cannot be made */
		fs.writeFileSync(path.join(dir, 'boot.html'), `<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>boot</title></head>
<body><main id="razor"></main>
<script type="module">
import RazorRuntime from '/razor/razor-rt.js';
import RazorTerminal from '/razor/razor-term.js';
import RazorWeb from '/razor/razor-web.js';

const how = new URLSearchParams(location.search).get('how');
const config = document.createElement('script');

config.textContent = how === 'config' ? '{ "name": ' : '{ "name": "fake", "args": ["out:hello", "exit:2"] }';
window.booted = RazorWeb.boot({
	runtime: RazorRuntime,
	Terminal: how === 'terminal' ? { create() { throw new Error('no terminal here'); } } : RazorTerminal,
	root: document.getElementById('razor'),
	wasm: fetch('/fake.wasm').then((r) => r.arrayBuffer()).then((b) => new Uint8Array(b)),
	config
});
</script>
</body></html>
`);
		server = ctx.start(ctx.node, [ctx.server, '--port', '0', dir], { stdin: 'ignore' });
		try {
			await server.waitOut('razor-serve: open ');
			port = Number(/open http:\/\/127\.0\.0\.1:(\d+)\//.exec(server.out())[1]);
			await withPage(ctx, `http://127.0.0.1:${port}/boot.html`, async (page) => {
				assert.equal((await ends(page, 'exited', 2)).text, 'hello');
				assert.equal(await page.evaluate('window.booted === window.razor'), true);
			});
			for (const [how, message] of [['config', /^razor: .*JSON/], ['terminal', /^razor: no terminal here$/]]) {
				await withPage(ctx, `http://127.0.0.1:${port}/boot.html?how=${how}`, async (page) => {
					const end = await ends(page, 'failed', null);

					assert.match(end.text, message);
					assert.deepEqual(await page.evaluate('[document.getElementById("razor").dataset.razorState, window.booted]'), ['failed', null]);
				});
			}
		} finally {
			server.child.kill('SIGTERM');
		}
		assert.equal((await server.done).status, 0);
	});
	//}}}
	//{{{  the driver as a program
	test('cdp.mjs as a program: steps on the command line, exit status 0, 1, or 77 without a browser', async (ctx) => {
		const driver = path.join(ctx.tests, 'cdp.mjs');
		const page = ctx.fileUrl(await packed(ctx, 'fake', 'fake'), query(['out:hello', 'keys:2', 'exit:3']));
		const trapped = ctx.fileUrl(await packed(ctx, 'fake', 'fake'), query(['out:before', 'trap']));
		const common =['--chrome', ctx.chrome, '--profile', ctx.file('chrome-profile-cdp'), '--timeout', '20'];
		let r;

		try {
			r = await ctx.runNode(driver, [...common, page, '--wait-text', 'hello', '--wait', 'window.razor.rt.stdin.active', '--keys', 'a\\n', '--wait-exit', '3', '--expect', 'key 10', '--eval', 'window.razor.status === 3', '--screenshot', ctx.file('pages', 'cdp.png'), '--print']);
			assert.deepEqual([r.status, r.stdout, r.stderr], [0, 'hello\nkey 97\nkey 10\n', '']);
			assert.ok(fs.statSync(ctx.file('pages', 'cdp.png')).size > 5000);
			r = await ctx.runNode(driver, [...common, page, '--wait-text', 'hello', '--expect', 'something else']);
			assert.equal(r.status, 1);
			assert.match(r.stderr, /^cdp: FAIL: the terminal does not show "something else"; it shows "hello"\n$/);
			/* a program that failed has a status too, and it is the one that counts */
			r = await ctx.runNode(driver, [...common, trapped, '--wait-exit', '134', '--expect', 'razor: fatal: unreachable']);
			assert.deepEqual([r.status, r.stderr], [0, '']);
			r = await ctx.runNode(driver, [...common, trapped, '--wait-exit', '0']);
			assert.deepEqual([r.status, r.stderr], [1, 'cdp: FAIL: the program failed with status 134, where status 0 was expected; the terminal shows "before\\nrazor: fatal: unreachable"\n']);
			r = await ctx.runNode(driver, [...common, page, '--wait-text', 'hello', '--wait', 'window.razor.rt.stdin.active', '--keys', 'ab', '--wait-exit', '4']);
			assert.deepEqual([r.status, r.stderr], [1, 'cdp: FAIL: the program exited with status 3, where status 4 was expected; the terminal shows "hello\\nkey 97\\nkey 98"\n']);
		} finally {
			fs.rmSync(ctx.file('chrome-profile-cdp'), { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
		}
		r = await ctx.runNode(driver, ['--chrome', ctx.file('no-such-chrome'), page, '--wait-exit', 'any']);
		assert.equal(r.status, 77);
		assert.match(r.stderr, /^cdp: SKIP: no Chrome found at /);
		r = await ctx.runNode(driver, []);
		assert.equal(r.status, 64);
	}, { timeout: 60000 });
	//}}}
}
