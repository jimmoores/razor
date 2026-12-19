#!/usr/bin/env node
/*
 *	check.mjs -- run one check of the web library's examples
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node check.mjs [option]... CHECK.mjs
 *
 *	  --build DIRECTORY     where the programs are (NAME.wasm, NAME.html);
 *	                        default: the current directory
 *	  --source DIRECTORY    where their sources are; default: where this
 *	                        file is
 *	  --host DIRECTORY      the JavaScript host of Razor (razor-node.mjs),
 *	                        to run a program outside a browser
 *	  --cdp FILE            the DevTools driver of the host's tests
 *	                        (runtime/wasmhost/tests/cdp.mjs), to run one in
 *	                        headless Chrome
 *	  --chrome PROGRAM      the browser (default: what the driver finds)
 *	  --timeout SECONDS     how long a wait may take, and the browser to
 *	                        start (default 30)
 *
 *	A check is a module whose default export is a function: it is given
 *	the object T below, opens pages or runs programs with it and says what
 *	it finds.  Exit status: 0 when every statement held, 1 when one did
 *	not, 77 when the check could not be made (no browser, no driver, no
 *	host: what automake takes for a skipped test), 64 for a wrong command
 *	line.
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

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const STATUS_FAIL = 1, STATUS_SKIP = 77, STATUS_USAGE = 64;

class Skip extends Error {}

//{{{  command line
const options = {
	build: process.cwd(), source: path.dirname(fileURLToPath(import.meta.url)), host: null, cdp: null, chrome: null, timeout: 30
};
const args = process.argv.slice(2);

while (args.length > 0 && args[0].startsWith('--')) {
	const name = args.shift().slice(2);

	if (!(name in options) || args.length === 0) {
		process.stderr.write('usage: check.mjs [--build DIRECTORY] [--source DIRECTORY] [--host DIRECTORY] [--cdp FILE] [--chrome PROGRAM] [--timeout SECONDS] CHECK.mjs\n');
		process.exit(STATUS_USAGE);
	}
	options[name] = name === 'timeout' ? Number(args.shift()) : args.shift();
}
if (args.length !== 1) {
	process.stderr.write('check.mjs: one check at a time\n');
	process.exit(STATUS_USAGE);
}

const checkFile = path.resolve(args[0]);
const checkName = path.basename(checkFile, '.mjs');
//}}}

let browser = null, profile = null;
const pages = [];
const say = (text) => process.stdout.write(text + '\n');

const t = {
	build: path.resolve(options.build),
	source: path.resolve(options.source),
	//{{{  saying what is found
	log: say,
	/* CONDITION must hold: WHAT says what that means */
	ok(condition, what) {
		if (!condition) {
			throw new Error('not so: ' + what);
		}
		say('ok    ' + what);
	},
	equal(actual, expected, what) {
		if (JSON.stringify(actual) !== JSON.stringify(expected)) {
			throw new Error(`not so: ${what}: ${JSON.stringify(actual)}, expected ${JSON.stringify(expected)}`);
		}
		say(`ok    ${what}: ${JSON.stringify(actual)}`);
	},
	skip(reason) {
		throw new Skip(reason);
	},
	sleep: (ms) => new Promise((resolve) => setTimeout(resolve, ms)),
	/* wait until the function CONDITION gives something true, and return it; WHAT says what is waited for */
	async until(condition, what) {
		const end = Date.now() + options.timeout * 1000;

		for (;;) {
			const value = await condition();

			if (value) {
				return value;
			}
			if (Date.now() >= end) {
				throw new Error('timed out waiting for ' + what);
			}
			await t.sleep(40);
		}
	},
	//}}}
	//{{{  run (name, { args, input })
	/* run the program NAME outside a browser: { status, stdout, stderr } */
	run(name, { args: programArgs = [], input = '' } = {}) {
		const host = options.host ? path.join(options.host, 'razor-node.mjs') : null;

		if (host === null || !fs.existsSync(host)) {
			throw new Skip('the host of Razor (razor-node.mjs) was not found: --host');
		}

		const r = spawnSync(process.execPath, [host, path.join(t.build, name + '.wasm'), ...programArgs], {
			input, encoding: 'utf8', timeout: options.timeout * 1000
		});

		if (r.error) {
			throw new Error(`${name} under node: ${r.error.message}`);
		}
		return { status: r.status, stdout: r.stdout, stderr: r.stderr };
	},
	//}}}
	//{{{  open (name, { before })
	/*
	 * the page NAME.html in a browser (the driver's page object; see
	 * cdp.mjs); BEFORE: script text that runs in the page before any
	 * of its own
	 */
	async open(name, pageOptions = {}) {
		const file = path.join(t.build, name + '.html');

		if (browser === null) {
			if (options.cdp === null || !fs.existsSync(options.cdp)) {
				throw new Skip('the DevTools driver (cdp.mjs) was not found: --cdp');
			}

			const { findChrome, launch } = await import(pathToFileURL(path.resolve(options.cdp)).href);
			const chrome = findChrome(options.chrome);

			if (chrome === null) {
				throw new Skip('no Chrome or Chromium was found (CHROME names one)');
			}
			profile = path.join(t.build, `check-profile-${checkName}-${process.pid}`);
			/* the browser gets as long to start as a wait may take (a driver that does not know startTimeout has a limit of its own) */
			browser = await launch({ chrome, profile, timeout: options.timeout * 1000, startTimeout: options.timeout * 1000 });
		}
		if (!fs.existsSync(file)) {
			throw new Error(`${file} is not there`);
		}

		const page = await browser.page(pathToFileURL(file).href, pageOptions);

		pages.push([name, page]);
		return page;
	},
	//}}}
	//{{{  what is in a page
	/*
	 * The place in the page of the middle of the pixel (X, Y) of the
	 * canvas SELECTOR, which is shown inside its border and its padding,
	 * or of the point (X, Y) of any other element, counted in pixels of
	 * the page from the inside of its border.  Where the boxes of the
	 * element are on the screen is what the browser itself says, with
	 * what a transformation or a zoom does to them, not a script of the
	 * page.
	 */
	async at(page, selector, x, y) {
		const group = 'check-at';
		const found = await page.send('Runtime.evaluate', { expression: `(() => {
			const e = document.querySelector(${JSON.stringify(selector)});

			if (e) e.scrollIntoView({ block: 'nearest' });
			return e;
		})()`, objectGroup: group });

		try {
			if (found.result.subtype === 'null' || found.result.objectId === undefined) {
				throw new Error(`no element ${selector} in the page`);
			}

			const { objectId } = found.result;
			const { model } = await page.send('DOM.getBoxModel', { objectId });
			const bitmap = (await page.send('Runtime.callFunctionOn', { objectId, returnByValue: true,
				functionDeclaration: 'function () { return this instanceof HTMLCanvasElement ? [this.width, this.height] : null; }' })).result.value;

			if (bitmap === null) {
				/* the corner inside the border */
				return [model.padding[0] + x + 0.5, model.padding[1] + y + 0.5];
			}

			/* the corners of the box that the bitmap is shown in, clockwise from the top left, and how far across and down it the pixel is */
			const q = model.content, fx = (x + 0.5) / bitmap[0], fy = (y + 0.5) / bitmap[1];

			return [q[0] + fx * (q[2] - q[0]) + fy * (q[6] - q[0]), q[1] + fx * (q[3] - q[1]) + fy * (q[7] - q[1])];
		} finally {
			await page.send('Runtime.releaseObjectGroup', { objectGroup: group });
		}
	},
	/* the pixel (X, Y) of the canvas SELECTOR as "#rrggbb", or "#rrggbbaa" when it is not opaque */
	async pixel(page, selector, x, y) {
		const hex = await page.evaluate(`(() => {
			const c = document.querySelector(${JSON.stringify(selector)});

			if (!c) return null;

			const d = c.getContext('2d').getImageData(${x}, ${y}, 1, 1).data;

			return '#' + Array.from(d.subarray(0, d[3] === 255 ? 3 : 4), (v) => v.toString(16).padStart(2, '0')).join('');
		})()`);

		if (hex === null) {
			throw new Error(`no canvas ${selector} in the page`);
		}
		return hex;
	},
	/*
	 * the screen of the terminal in the element SELECTOR as the page
	 * shows it, lines without the blanks at their ends (a terminal
	 * brings the page up to date when the browser next paints: that is
	 * waited for)
	 */
	screen(page, selector) {
		return page.evaluate(`new Promise((resolve) => {
			let frames = 2, read = false;
			const answer = () => {
				const e = document.querySelector(${JSON.stringify(selector)});

				if (!read) {
					read = true;
					resolve(e ? Array.from(e.querySelectorAll('.razor-term-screen .razor-term-row'), (row) => row.textContent.replace(/\\s+$/, '')).join('\\n') : null);
				}
			};
			const frame = () => {
				if (--frames > 0) {
					requestAnimationFrame(frame);
				} else {
					answer();
				}
			};

			requestAnimationFrame(frame);
			setTimeout(answer, 500);
		})`);
	},
	/*
	 * A reader of the lines that a program writes about what happens
	 * to it: those in the terminal of PAGE that start with PREFIX and
	 * that SKIP (a RegExp, if given) does not match.  The result is a
	 * function (EXPECTED, WHAT): the next lines must be those of the
	 * list EXPECTED, each a text or a RegExp, and WHAT says what that
	 * means.  Its catchUp () takes all the lines there are as read.
	 */
	follow(page, prefix, skip = null) {
		const lines = async () => (await page.text(true)).split('\n').map((line) => line.trimEnd())
			.filter((line) => line.startsWith(prefix) && !(skip && skip.test(line)));
		let seen = 0;
		const expect = async (expected, what) => {
			let all;

			try {
				all = await t.until(async () => {
					const now = await lines();

					return now.length >= seen + expected.length ? now : null;
				}, what);
			} catch (e) {
				throw new Error(`not so: ${what}: the program reported ${JSON.stringify((await lines()).slice(seen))}, expected ${JSON.stringify(expected.map(String))}`);
			}

			const got = all.slice(seen, seen + expected.length);

			if (!expected.every((line, i) => (line instanceof RegExp ? line.test(got[i]) : line === got[i]))) {
				throw new Error(`not so: ${what}: the program reported ${JSON.stringify(got)}, expected ${JSON.stringify(expected.map(String))}`);
			}
			seen += expected.length;
			say(`ok    ${what}: ${JSON.stringify(got)}`);
		};

		expect.lines = lines;
		expect.catchUp = async () => {
			seen = (await lines()).length;
		};
		return expect;
	},
	/*
	 * The events that the element SELECTOR of PAGE has listeners for, as
	 * the browser itself tells (not what a script of the page can see):
	 * "TYPE", or "TYPE (capture)", once for each listener
	 */
	async listeners(page, selector) {
		const group = 'check-listeners';
		const found = await page.send('Runtime.evaluate', { expression: `document.querySelector(${JSON.stringify(selector)})`, objectGroup: group });

		try {
			if (found.result.subtype === 'null' || found.result.objectId === undefined) {
				throw new Error(`no element ${selector} in the page`);
			}

			const { listeners } = await page.send('DOMDebugger.getEventListeners', { objectId: found.result.objectId });

			return listeners.map((l) => l.type + (l.useCapture ? ' (capture)' : ''));
		} finally {
			await page.send('Runtime.releaseObjectGroup', { objectGroup: group });
		}
	},
	/*
	 * How much PAGE works while nothing is done to it for MILLISECONDS:
	 * the time that the tasks of its main thread take (scripts, layout,
	 * painting; a program runs there), in milliseconds.
	 */
	async busy(page, milliseconds) {
		const tasks = async () => (await page.send('Performance.getMetrics')).metrics.find((m) => m.name === 'TaskDuration').value;

		await page.send('Performance.enable');

		const before = await tasks();

		await t.sleep(milliseconds);
		return Math.round(((await tasks()) - before) * 1000);
	},
	/* wait until EXPRESSION (text, evaluated in the page) is true; WHAT says what is waited for */
	async wait(page, expression, what) {
		await page.waitFor(expression, { what, show: async () => 'the terminal shows ' + JSON.stringify(await page.text(true)) });
		say('ok    ' + what);
	},
	async waitText(page, text) {
		await page.waitText(text);
		say('ok    the terminal shows ' + JSON.stringify(text));
	},
	/* the program of the page must end with STATUS; gives the terminal's text */
	async waitExit(page, status = 0) {
		const end = await page.waitExit();

		if (end.state !== 'exited' || end.status !== status) {
			throw new Error(`not so: the program ends with status ${status}: it has ${end.state} with status ${end.status}; the terminal shows ${JSON.stringify(end.text)}`);
		}
		say(`ok    the program ends with status ${status}`);
		return end.text;
	}
	//}}}
};

//{{{  run the check
let status = 0;

try {
	const check = (await import(pathToFileURL(checkFile).href)).default;

	await check(t);
	/* what went wrong in a page without the check looking for it */
	for (const [name, page] of pages) {
		if (page.errors.length > 0 && !page.errorsExpected) {
			throw new Error(`the page of ${name} reported errors: ${JSON.stringify(page.errors)}`);
		}

		/* a packed page has everything in its one file: it must not have asked for anything else */
		const fetched = await page.evaluate(`performance.getEntriesByType('resource').map((e) => e.name).filter((name) => !/^(data|blob):/.test(name))`);

		if (fetched.length > 0) {
			throw new Error(`the page of ${name} fetched ${JSON.stringify(fetched)}`);
		}
		say(`ok    the page of ${name} (${(await page.evaluate('location.protocol'))}) asked for nothing but its own file`);
	}
	say(`PASS  ${checkName}`);
} catch (e) {
	if (e instanceof Skip) {
		say(`SKIP  ${checkName}: ${e.message}`);
		status = STATUS_SKIP;
	} else {
		say(`FAIL  ${checkName}: ${e.message}`);
		for (const [name, page] of pages) {
			try {
				say(`      ${name}: the terminal shows ${JSON.stringify(await page.text(true))}`);
				say(`      ${name}: console ${JSON.stringify(page.console)}, errors ${JSON.stringify(page.errors)}`);
			} catch (x) {
				/* the page is gone */
			}
		}
		status = STATUS_FAIL;
	}
}
if (browser !== null) {
	await browser.close();
}
if (profile !== null) {
	try {
		fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
	} catch (e) {
		/* a browser that is still there writes into it: the result of the check stands */
		say(`      the profile of the browser, ${profile}, could not be removed: ${e.message}`);
	}
}
process.exit(status);
//}}}
