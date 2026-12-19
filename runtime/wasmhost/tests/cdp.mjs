#!/usr/bin/env node
/*
 *	cdp.mjs -- drive a page in headless Chrome over the DevTools protocol
 *	Copyright (C) 2026 The Razor developers
 *
 *	With what node has built in (a child process, a WebSocket) and no
 *	package.  It is the driver of the host's browser tests, and it can
 *	check any page that razor-pack.mjs wrote:
 *
 *	as a module:   import { findChrome, launch } from './cdp.mjs';
 *	               const browser = await launch({ chrome, profile });
 *	               const page = await browser.page(url);
 *	               await page.waitExit();  page.text();  page.key('a');  ...
 *
 *	as a program:  node cdp.mjs [--chrome PROGRAM] [--timeout SECONDS]
 *	                   PAGE [STEP]...          (see USAGE below)
 *
 *	The pages of the Razor host say how far their program is in the
 *	attributes data-razor-state and data-razor-status of the document
 *	element, and window.razor has the rest (razor-web.js).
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

import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

//{{{  constants
const USAGE = `usage: cdp.mjs [--chrome PROGRAM] [--profile DIRECTORY] [--timeout SECONDS] PAGE [STEP]...

PAGE is a file or an address.  The steps are carried out in order:

  --wait-text TEXT        wait until the terminal shows TEXT
  --expect TEXT           the terminal (with what has scrolled off) must show TEXT now
  --keys TEXT             type TEXT; \\n is Enter, \\t Tab, \\e Escape, \\b Backspace,
                          \\^C Control-C (any letter), \\[A \\[B \\[C \\[D the arrow keys
  --click X,Y             click at a place of the page
  --click-on SELECTOR     click in the middle of an element
  --move X,Y              move the mouse there
  --drag X1,Y1,X2,Y2      press the button at the first place, release it at the second
  --eval EXPRESSION       must give something true (a promise is waited for)
  --wait EXPRESSION       wait until EXPRESSION gives something true
  --wait-exit STATUS      wait until the program has ended, and check its exit status
                          (whether it exited or failed: 134 after a trap), or "any"
  --sleep MILLISECONDS
  --screenshot FILE.png
  --print                 print the terminal's text

Exit status: 0 when every step succeeded, 1 when one failed, 77 when no Chrome
was found (what automake takes for a skipped test), 64 for a wrong command line.
`;

const STATUS_SKIP = 77, STATUS_USAGE = 64;

/*
 * In the page: the object of its program (window.razor), or null while
 * there is none.  Until the page has made it, window.razor can be the
 * element with the id "razor", which a browser makes a property of
 * window as it does with every element that has an id.
 */
const RAZOR = `(window.razor && typeof window.razor.text === 'function' ? window.razor : null)`;

/*
 * In the page: the terminal's text (ALL: with the lines that have
 * scrolled off).  Without a program object it is the text of the
 * element with the id "razor": a page that failed before its program
 * could start shows there why.
 */
const TEXT = (all) => `((razor, root) => (razor ? razor.text(${all ? 'true' : 'false'}) : root ? root.textContent : ''))(${RAZOR}, document.getElementById('razor'))`;

/* where Chrome is, when nobody says */
const CHROME_PLACES = [
	'/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
	'/Applications/Chromium.app/Contents/MacOS/Chromium',
	path.join(os.homedir(), 'Applications/Google Chrome.app/Contents/MacOS/Google Chrome'),
	path.join(os.homedir(), 'Applications/Chromium.app/Contents/MacOS/Chromium')
];
const CHROME_NAMES = ['google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser', 'chrome'];

/*
 * A browser for one test run: nothing shown, nothing kept, and nothing
 * fetched from anywhere (no name or address resolves, except this
 * machine's own 127.0.0.1).
 */
const CHROME_ARGS = [
	'--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--remote-debugging-port=0',
	'--disable-background-networking', '--disable-component-update', '--disable-sync', '--disable-default-apps',
	'--disable-extensions', '--disable-domain-reliability', '--disable-client-side-phishing-detection', '--no-pings',
	'--metrics-recording-only', '--disable-features=MediaRouter,DialMediaRouteProvider,OptimizationHints,Translate',
	'--host-resolver-rules=MAP * ~NOTFOUND , EXCLUDE 127.0.0.1', '--window-size=1100,900'
];

const MODIFIER = { alt: 1, ctrl: 2, meta: 4, shift: 8 };

/* keys that are not characters: [code, Windows virtual key code, text] */
const NAMED_KEYS = {
	Enter: ['Enter', 13, '\r'], Tab: ['Tab', 9, '\t'], Backspace: ['Backspace', 8, null], Escape: ['Escape', 27, null],
	ArrowUp: ['ArrowUp', 38, null], ArrowDown: ['ArrowDown', 40, null], ArrowLeft: ['ArrowLeft', 37, null], ArrowRight: ['ArrowRight', 39, null],
	Home: ['Home', 36, null], End: ['End', 35, null], PageUp: ['PageUp', 33, null], PageDown: ['PageDown', 34, null],
	Delete: ['Delete', 46, null], Insert: ['Insert', 45, null], F2: ['F2', 113, null]
};

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
//}}}
//{{{  export function findChrome(explicit)
/*
 *	The Chrome (or Chromium) program to use: EXPLICIT, else what the
 *	environment variable CHROME names, else one in the usual places.
 *	null when there is none.
 */
export function findChrome(explicit) {
	const named = explicit || process.env.CHROME;

	if (named) {
		return fs.existsSync(named) ? named : null;
	}
	for (const place of CHROME_PLACES) {
		if (fs.existsSync(place)) {
			return place;
		}
	}
	for (const dir of (process.env.PATH || '').split(path.delimiter)) {
		for (const name of CHROME_NAMES) {
			if (dir !== '' && fs.existsSync(path.join(dir, name))) {
				return path.join(dir, name);
			}
		}
	}
	return null;
}
//}}}
//{{{  class Page
/* one tab; made by Browser.page () */
class Page {
	constructor(browser, targetId, sessionId) {
		this.browser = browser;
		this.targetId = targetId;
		this.sessionId = sessionId;
		/* what went wrong in the page: uncaught exceptions and console.error */
		this.errors = [];
		/* everything the page wrote to the console: { type, text } */
		this.console = [];
		this.loaded = false;
	}
	//{{{  the protocol
	send(method, params = {}) {
		return this.browser.send(method, params, this.sessionId);
	}
	/* a protocol event for this tab */
	handle(method, params) {
		if (method === 'Runtime.exceptionThrown') {
			const d = params.exceptionDetails;

			this.errors.push((d.exception && d.exception.description) || d.text || 'exception');
		} else if (method === 'Runtime.consoleAPICalled') {
			const text = params.args.map((a) => (a.value !== undefined ? String(a.value) : a.description || a.type)).join(' ');

			this.console.push({ type: params.type, text });
			if (params.type === 'error') {
				this.errors.push(text);
			}
		} else if (method === 'Page.loadEventFired') {
			this.loaded = true;
		}
	}
	//}}}
	//{{{  evaluate, waitFor
	/* the value of EXPRESSION in the page (a promise is waited for); throws when the page does */
	async evaluate(expression) {
		const r = await this.send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });

		if (r.exceptionDetails) {
			throw new Error('in the page: ' + ((r.exceptionDetails.exception && r.exceptionDetails.exception.description) || r.exceptionDetails.text));
		}
		return r.result.value;
	}
	/* wait until EXPRESSION is true in the page, and return its value */
	async waitFor(expression, options = {}) {
		const end = Date.now() + (options.timeout || this.browser.timeout);

		for (;;) {
			const value = await this.evaluate(expression);

			if (value) {
				return value;
			}
			if (Date.now() >= end) {
				throw new Error(`timed out waiting for ${options.what || expression}` + (options.show ? '; ' + await options.show() : ''));
			}
			await sleep(40);
		}
	}
	//}}}
	//{{{  input
	/*
	 * Press and release a key.  KEY is a character or the name of a
	 * key (Enter, ArrowUp, ...); modifiers: { ctrl, shift, alt, meta }.
	 */
	async key(key, modifiers = {}) {
		const bits = Object.keys(MODIFIER).reduce((n, m) => n | (modifiers[m] ? MODIFIER[m] : 0), 0);
		const named = NAMED_KEYS[key];
		const event = { key, modifiers: bits };

		if (named) {
			event.code = named[0];
			event.windowsVirtualKeyCode = named[1];
			if (named[2] !== null && !(bits & (MODIFIER.ctrl | MODIFIER.meta))) {
				event.text = named[2];
			}
		} else {
			const upper = key.toUpperCase();

			if (/^[A-Z]$/.test(upper)) {
				event.code = 'Key' + upper;
				event.windowsVirtualKeyCode = upper.charCodeAt(0);
			} else if (/^[0-9]$/.test(key)) {
				event.code = 'Digit' + key;
				event.windowsVirtualKeyCode = key.charCodeAt(0);
			} else if (key === ' ') {
				event.code = 'Space';
				event.windowsVirtualKeyCode = 32;
			}
			if (!(bits & (MODIFIER.ctrl | MODIFIER.meta))) {
				event.text = key;
			}
		}
		await this.send('Input.dispatchKeyEvent', { type: event.text === undefined ? 'rawKeyDown' : 'keyDown', ...event });
		await this.send('Input.dispatchKeyEvent', { type: 'keyUp', ...event, text: undefined });
	}
	/* type TEXT, a key for each character; a line feed is the Enter key */
	async type(text) {
		for (const ch of text) {
			await this.key(ch === '\n' ? 'Enter' : ch === '\t' ? 'Tab' : ch);
		}
	}
	async mouse(type, x, y, extra = {}) {
		await this.send('Input.dispatchMouseEvent', { type, x, y, button: 'none', ...extra });
	}
	async move(x, y) {
		await this.mouse('mouseMoved', x, y);
	}
	async click(x, y) {
		await this.mouse('mouseMoved', x, y);
		await this.mouse('mousePressed', x, y, { button: 'left', buttons: 1, clickCount: 1 });
		await this.mouse('mouseReleased', x, y, { button: 'left', buttons: 0, clickCount: 1 });
	}
	async drag(x1, y1, x2, y2) {
		await this.mouse('mouseMoved', x1, y1);
		await this.mouse('mousePressed', x1, y1, { button: 'left', buttons: 1, clickCount: 1 });
		for (let i = 1; i <= 4; i++) {
			await this.mouse('mouseMoved', x1 + (x2 - x1) * i / 4, y1 + (y2 - y1) * i / 4, { button: 'left', buttons: 1 });
		}
		await this.mouse('mouseReleased', x2, y2, { button: 'left', buttons: 0, clickCount: 1 });
	}
	/* the middle of the element SELECTOR finds, in page coordinates */
	async centre(selector) {
		const at = await this.evaluate(`(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) return null; e.scrollIntoView({ block: 'nearest' }); const r = e.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; })()`);

		if (!at) {
			throw new Error(`no element ${selector} in the page`);
		}
		return at;
	}
	async clickOn(selector) {
		const [x, y] = await this.centre(selector);

		await this.click(x, y);
	}
	//}}}
	//{{{  the Razor program of the page
	/* the terminal's text (see TEXT); ALL: with the lines that have scrolled off */
	text(all = false) {
		return this.evaluate(TEXT(all));
	}
	/* wait until the terminal shows TEXT (anywhere, scrolled-off lines included) */
	async waitText(text, options = {}) {
		await this.waitFor(`${TEXT(true)}.includes(${JSON.stringify(text)})`, {
			...options,
			what: `the text ${JSON.stringify(text)}`,
			show: async () => 'the terminal shows ' + JSON.stringify(await this.text(true))
		});
	}
	/* wait until the program has ended (or could not be run); { state, status, text } */
	async waitExit(options = {}) {
		await this.waitFor(`['exited', 'failed'].includes(document.documentElement.dataset.razorState)`, {
			...options,
			what: 'the end of the program',
			show: async () => 'the terminal shows ' + JSON.stringify(await this.text(true))
		});
		return this.evaluate(`({ state: document.documentElement.dataset.razorState, status: document.documentElement.dataset.razorStatus === undefined ? null : Number(document.documentElement.dataset.razorStatus), text: ${TEXT(true)} })`);
	}
	//}}}
	async screenshot(file) {
		const shot = await this.send('Page.captureScreenshot', { format: 'png' });

		fs.writeFileSync(file, Buffer.from(shot.data, 'base64'));
	}
	async close() {
		this.browser.pages.delete(this.sessionId);
		try {
			await this.browser.send('Target.closeTarget', { targetId: this.targetId });
		} catch (e) {
			/* gone already */
		}
	}
}
//}}}
//{{{  class Browser
/* a running Chrome; made by launch () */
class Browser {
	constructor(child, socket, profile, ownsProfile, timeout) {
		this.child = child;
		this.socket = socket;
		this.profile = profile;
		this.ownsProfile = ownsProfile;
		/* how long waitFor () waits when it is not told */
		this.timeout = timeout;
		this.pages = new Map();
		this.pending = new Map();
		this.nextId = 0;
		this.closed = false;
		socket.addEventListener('message', (m) => {
			const d = JSON.parse(m.data);

			if (d.id !== undefined && this.pending.has(d.id)) {
				const { resolve, reject, method } = this.pending.get(d.id);

				this.pending.delete(d.id);
				if (d.error) {
					reject(new Error(`${method}: ${d.error.message}`));
				} else {
					resolve(d.result);
				}
			} else if (d.method && d.sessionId && this.pages.has(d.sessionId)) {
				this.pages.get(d.sessionId).handle(d.method, d.params);
			}
		});
		socket.addEventListener('close', () => {
			for (const { reject, method } of this.pending.values()) {
				reject(new Error(`${method}: the browser has gone`));
			}
			this.pending.clear();
		});
	}
	send(method, params = {}, sessionId) {
		return new Promise((resolve, reject) => {
			const id = ++this.nextId;

			this.pending.set(id, { resolve, reject, method });
			this.socket.send(JSON.stringify({ id, method, params, sessionId }));
		});
	}
	/*
	 * Opens URL in a new tab and returns it once the page has loaded.
	 * options.before: script text that runs in the page before any of
	 * its own.
	 */
	async page(url, options = {}) {
		const { targetId } = await this.send('Target.createTarget', { url: 'about:blank' });
		const { sessionId } = await this.send('Target.attachToTarget', { targetId, flatten: true });
		const page = new Page(this, targetId, sessionId);
		const end = Date.now() + this.timeout;

		this.pages.set(sessionId, page);
		await page.send('Page.enable');
		await page.send('Runtime.enable');
		/* a tab in a browser without a window never has the focus by itself, and keys go to what has it */
		await page.send('Emulation.setFocusEmulationEnabled', { enabled: true });
		if (options.before) {
			await page.send('Page.addScriptToEvaluateOnNewDocument', { source: options.before });
		}
		page.loaded = false;
		await page.send('Page.navigate', { url });
		while (!page.loaded) {
			if (Date.now() >= end) {
				throw new Error(`${url}: the page did not load`);
			}
			await sleep(20);
		}
		return page;
	}
	async close() {
		if (this.closed) {
			return;
		}
		this.closed = true;
		try {
			await Promise.race([this.send('Browser.close'), sleep(2000)]);
		} catch (e) {
			/* gone already */
		}
		for (let i = 0; i < 100 && this.child.exitCode === null && this.child.signalCode === null; i++) {
			await sleep(30);
		}
		if (this.child.exitCode === null && this.child.signalCode === null) {
			this.child.kill('SIGKILL');
			await sleep(100);
		}
		if (this.ownsProfile) {
			fs.rmSync(this.profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
		}
	}
}
//}}}
//{{{  export async function launch(options)
/*
 *	Starts Chrome and returns the Browser.  options: chrome (the
 *	program; default findChrome ()), profile (a directory for the
 *	browser's own files, made if need be and left behind; default: a
 *	new one in the temporary directory, removed by close ()), args
 *	(more arguments), timeout (milliseconds that waits may take;
 *	default 30000), startTimeout (milliseconds that the browser may
 *	take to start; default 20000).
 */
export async function launch(options = {}) {
	const chrome = options.chrome || findChrome();
	const ownsProfile = !options.profile;
	const profile = options.profile || fs.mkdtempSync(path.join(os.tmpdir(), 'razor-cdp-'));
	let child, socket, log = '';

	if (!chrome) {
		throw new Error('no Chrome found (set CHROME to the program)');
	}
	if (typeof WebSocket !== 'function') {
		throw new Error('this node has no WebSocket (version 22 or later has)');
	}
	fs.mkdirSync(profile, { recursive: true });
	child = spawn(chrome, [...CHROME_ARGS, '--user-data-dir=' + profile, ...(options.args || []), 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
	/* whatever happens to this process, the browser must not stay behind, nor the files it made for itself */
	process.on('exit', () => {
		if (child.exitCode === null && child.signalCode === null) {
			child.kill('SIGKILL');
			if (ownsProfile) {
				try {
					fs.rmSync(profile, { recursive: true, force: true });
				} catch (e) {
					/* its other processes may still be writing there */
				}
			}
		}
	});

	const address = await new Promise((resolve, reject) => {
		const timer = setTimeout(() => reject(new Error('Chrome did not start: ' + log.slice(-400))), options.startTimeout || 20000);

		child.stderr.on('data', (data) => {
			const m = /DevTools listening on (ws:\/\/\S+)/.exec(log += data);

			if (m) {
				clearTimeout(timer);
				resolve(m[1]);
			}
		});
		child.on('error', (e) => {
			clearTimeout(timer);
			reject(new Error(`${chrome}: ${e.message}`));
		});
		child.on('exit', (code) => {
			clearTimeout(timer);
			reject(new Error(`Chrome ended at once (status ${code}): ` + log.slice(-400)));
		});
	}).catch((e) => {
		/* a browser that did not start leaves nothing behind */
		if (child.exitCode === null && child.signalCode === null) {
			child.kill('SIGKILL');
		}
		if (ownsProfile) {
			try {
				fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
			} catch (e2) {
				/* the error to report is the first one */
			}
		}
		throw e;
	});

	socket = new WebSocket(address);
	await new Promise((resolve, reject) => {
		socket.addEventListener('open', resolve);
		socket.addEventListener('error', () => reject(new Error('cannot talk to Chrome')));
	});
	return new Browser(child, socket, profile, ownsProfile, options.timeout || 30000);
}
//}}}
//{{{  the program
/* the keys that a --keys text stands for: [key, modifiers] each */
function parseKeys(text) {
	const keys = [];

	for (let i = 0; i < text.length; i++) {
		const c = text[i], d = text[i + 1];

		if (c !== '\\' || d === undefined) {
			keys.push([c === '\n' ? 'Enter' : c === '\t' ? 'Tab' : c, {}]);
			continue;
		}
		i++;
		if (d === '^' && text[i + 1] !== undefined) {
			keys.push([text[++i].toLowerCase(), { ctrl: true }]);
		} else if (d === '[' && 'ABCD'.includes(text[i + 1])) {
			keys.push([{ A: 'ArrowUp', B: 'ArrowDown', C: 'ArrowRight', D: 'ArrowLeft' }[text[++i]], {}]);
		} else {
			keys.push([{ n: 'Enter', t: 'Tab', e: 'Escape', b: 'Backspace' }[d] || d, {}]);
		}
	}
	return keys;
}

async function main(argv) {
	const steps = [];
	let chrome, profile, timeout = 30, target = null, browser = null, status = 0;
	const usage = (text) => {
		process.stderr.write(`cdp: ${text}\n${USAGE}`);
		process.exit(STATUS_USAGE);
	};

	//{{{  command line
	for (let i = 0; i < argv.length; i++) {
		const a = argv[i];
		const need = () => {
			if (++i >= argv.length) {
				usage(`${a} needs a value`);
			}
			return argv[i];
		};

		if (a === '--help' || a === '-h') {
			process.stdout.write(USAGE);
			process.exit(0);
		} else if (a === '--chrome') {
			chrome = need();
		} else if (a === '--profile') {
			profile = need();
		} else if (a === '--timeout') {
			timeout = Number(need());
		} else if (a === '--print') {
			steps.push([a]);
		} else if (['--wait-text', '--expect', '--keys', '--click', '--click-on', '--move', '--drag', '--eval', '--wait', '--wait-exit', '--sleep', '--screenshot'].includes(a)) {
			steps.push([a, need()]);
		} else if (a.startsWith('-')) {
			usage(`unknown option ${a}`);
		} else if (target !== null) {
			usage('one page at a time');
		} else {
			target = a;
		}
	}
	if (target === null) {
		usage('no page named');
	}
	if (!(timeout > 0)) {
		usage('--timeout: not a time');
	}
	//}}}
	if (findChrome(chrome) === null) {
		process.stderr.write(`cdp: SKIP: no Chrome found${chrome ? ' at ' + chrome : ' (set CHROME to the program)'}\n`);
		process.exit(STATUS_SKIP);
	}
	try {
		const numbers = (text, n) => {
			const list = text.split(',').map(Number);

			if (list.length !== n || list.some((v) => !Number.isFinite(v))) {
				throw new Error(`"${text}": ${n} numbers with commas between them are needed`);
			}
			return list;
		};
		let page;

		browser = await launch({ chrome: findChrome(chrome), profile, timeout: timeout * 1000 });
		page = await browser.page(/^[a-z][a-z0-9+.-]*:\/\//i.test(target) ? target : pathToFileURL(path.resolve(target)).href);
		for (const [step, value] of steps) {
			switch (step) {
			case '--wait-text':
				await page.waitText(value);
				break;
			case '--expect': {
				const text = await page.text(true);

				if (!text.includes(value)) {
					throw new Error(`the terminal does not show ${JSON.stringify(value)}; it shows ${JSON.stringify(text)}`);
				}
				break;
			}
			case '--keys':
				for (const [key, modifiers] of parseKeys(value)) {
					await page.key(key, modifiers);
				}
				break;
			case '--click':
				await page.click(...numbers(value, 2));
				break;
			case '--click-on':
				await page.clickOn(value);
				break;
			case '--move':
				await page.move(...numbers(value, 2));
				break;
			case '--drag':
				await page.drag(...numbers(value, 4));
				break;
			case '--eval':
				if (!await page.evaluate(value)) {
					throw new Error(`${value}: not true`);
				}
				break;
			case '--wait':
				await page.waitFor(value);
				break;
			case '--wait-exit': {
				/* the status alone counts: a program that failed has one too (134 after a trap), or none when it could not be started */
				const end = await page.waitExit();

				if (value !== 'any' && end.status !== Number(value)) {
					throw new Error(`the program ${end.state} ${end.status === null ? 'without a status' : 'with status ' + end.status}, where status ${value} was expected; the terminal shows ${JSON.stringify(end.text)}`);
				}
				break;
			}
			case '--sleep':
				await sleep(Number(value));
				break;
			case '--screenshot':
				await page.screenshot(value);
				break;
			case '--print':
				process.stdout.write(await page.text(true) + '\n');
				break;
			}
		}
		if (page.errors.length > 0) {
			throw new Error('errors in the page: ' + page.errors.join('; '));
		}
	} catch (e) {
		process.stderr.write(`cdp: FAIL: ${e.message}\n`);
		status = 1;
	}
	if (browser !== null) {
		await browser.close();
	}
	process.exit(status);
}

if (process.argv[1] && fs.existsSync(process.argv[1]) && fs.realpathSync(process.argv[1]) === fs.realpathSync(fileURLToPath(import.meta.url))) {
	main(process.argv.slice(2));
}
//}}}
