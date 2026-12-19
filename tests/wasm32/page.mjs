#!/usr/bin/env node
/*
 *	page.mjs -- run packed pages in one headless Chrome and say how each ended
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
 *
 *	usage: node page.mjs --cdp CDP.MJS [--limit SECONDS] [--keys TEXT]
 *	           [--query ?TEXT] [--steps JSON] [--before SCRIPT] [--together]
 *	           PAGE.html ...
 *
 *	CDP.MJS is the DevTools driver of the JavaScript host
 *	(runtime/wasmhost/tests/cdp.mjs).  Each page is opened from its file
 *	(or from its address, when the argument is one that begins with
 *	http), KEYS are typed once its program runs, the steps are carried
 *	out, and the end of the program is waited for (LIMIT seconds; default
 *	15).  With --together all the pages are opened first, each in a tab
 *	of its own, so that their programs run at the same time.
 *	One line of JSON is printed for each page:
 *
 *	  page      the file
 *	  state     data-razor-state of the document at the end
 *	  status    the exit status the page reports (null: none)
 *	  text      the terminal, with what has scrolled off
 *	  line      the status line of the page
 *	  errors    uncaught errors of the page; console: what it logged
 *	  seconds   from opening the page to its end
 *	  timeout   true when the program had not ended in time
 *	  values    what the steps of kind "eval" gave
 *
 *	A step is an object with one of: {"keys": TEXT}, {"waitText": TEXT},
 *	{"sleep": MILLISECONDS}, {"click": SELECTOR}, {"eval": EXPRESSION},
 *	{"wait": EXPRESSION}, {"reload": true}.
 *
 *	SCRIPT of --before runs in each page before any script of its own.
 *
 *	Exit status: 0, or 77 when no Chrome was found.
 */
import path from 'node:path';
import { pathToFileURL } from 'node:url';

let limit = 15, keys = null, query = '', cdp = null, steps = [], before = null, together = false;
const files = [];
const argv = process.argv.slice(2);

for (let i = 0; i < argv.length; i++) {
	if (argv[i] === '--limit') {
		limit = Number(argv[++i]);
	} else if (argv[i] === '--keys') {
		keys = argv[++i];
	} else if (argv[i] === '--query') {
		query = argv[++i];
	} else if (argv[i] === '--cdp') {
		cdp = argv[++i];
	} else if (argv[i] === '--steps') {
		steps = JSON.parse(argv[++i]);
	} else if (argv[i] === '--before') {
		before = argv[++i];
	} else if (argv[i] === '--together') {
		together = true;
	} else {
		files.push(argv[i]);
	}
}
if (!cdp) {
	console.error('page.mjs: --cdp is needed');
	process.exit(64);
}

const { launch, findChrome } = await import(pathToFileURL(path.resolve(cdp)).href);
const START_MS = 60000;

if (!findChrome()) {
	console.error('page.mjs: no Chrome found (set CHROME to the program)');
	process.exit(77);
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/* the browser is ended when this process exits: a signal must not keep it from that */
for (const name of ['SIGINT', 'SIGTERM', 'SIGHUP']) {
	process.on(name, () => process.exit(1));
}

/* on a busy machine a browser can take long to start, and that is not what is tested */
const browser = await launch({ timeout: limit * 1000, startTimeout: START_MS });
const started = `document.documentElement.dataset.razorState !== undefined && document.documentElement.dataset.razorState !== 'loading'`;

/* a file of this machine, or an address that a server answers */
const address = (file) => (/^https?:/.test(file) ? file : pathToFileURL(path.resolve(file)).href + query);

const open = async (file) => {
	const tab = { file, began: Date.now(), out: { page: file, values: [] }, page: null };

	try {
		tab.page = await browser.page(address(file), before === null ? {} : { before });
	} catch (e) {
		tab.out.error = String(e.message);
	}
	return tab;
};

const finish = async (tab) => {
	const { page, out } = tab;

	if (page !== null) {
		try {
			try {
				if (keys !== null || steps.length > 0) {
					await page.waitFor(started, { what: 'the program to start' });
				}
				if (keys !== null) {
					await page.type(keys);
				}
				for (const step of steps) {
					if (step.keys !== undefined) {
						await page.type(step.keys);
					} else if (step.waitText !== undefined) {
						await page.waitText(step.waitText);
					} else if (step.sleep !== undefined) {
						await sleep(step.sleep);
					} else if (step.click !== undefined) {
						await page.clickOn(step.click);
					} else if (step.eval !== undefined) {
						out.values.push(await page.evaluate(step.eval));
					} else if (step.wait !== undefined) {
						await page.waitFor(step.wait, { what: step.wait });
					} else if (step.reload !== undefined) {
						page.loaded = false;
						await page.send('Page.reload');
						while (!page.loaded) {
							await sleep(20);
						}
						await page.waitFor(started, { what: 'the program to start again' });
					}
				}
				Object.assign(out, await page.waitExit());
			} catch (e) {
				out.timeout = true;
				out.state = await page.evaluate('document.documentElement.dataset.razorState');
				out.status = null;
				out.text = await page.text(true);
				out.why = String(e.message).slice(0, 300);
			}
			out.line = await page.evaluate(`(() => { const e = document.querySelector('.razor-state'); return e ? e.textContent : null; })()`);
			out.errors = page.errors;
			out.console = page.console;
			await page.close();
		} catch (e) {
			out.error = String(e.message);
		}
	}
	out.seconds = (Date.now() - tab.began) / 1000;
	console.log(JSON.stringify(out));
};

if (together) {
	/* all the pages are open, each in a tab of its own, before the first is waited for */
	const tabs = [];

	for (const file of files) {
		tabs.push(await open(file));
	}
	for (const tab of tabs) {
		await finish(tab);
	}
} else {
	for (const file of files) {
		await finish(await open(file));
	}
}
await browser.close();
process.exit(0);
