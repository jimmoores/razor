/*
 *	razor-plugin-test.js -- the plug-in of the host's tests, and a small
 *	example of how a plug-in is written
 *	Copyright (C) 2026 The Razor developers
 *
 *	A plug-in provides functions of the "razor" import module to the
 *	WebAssembly program.  It is a file like this one: no import
 *	statement, and one export, as the last line, of a function that is
 *	called once with the runtime (before the program is instantiated)
 *	and returns the functions.  tests/fake.c is the program that calls
 *	these.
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

const RazorTestPlugin = (rt) => {
	/* in a page, rt.host has the document and the element that programs put their own elements into */
	const page = rt.host.kind === 'browser' ? rt.host : null;
	const elements = [];
	const timers = new Set();
	let clicks = 0;
	/* the tests ask (under node) for a trace of the calls the runtime makes to the plug-in */
	const trace = typeof process !== 'undefined' && process.env && process.env.RAZOR_TEST_TRACE
		? (text) => rt.diag('test plug-in: ' + text)
		: () => {};

	return {
		name: 'test',
		/* what razor.host_caps reports while this plug-in is in use */
		caps: page ? rt.CAP.DOM : 0,
		imports: {
			/* numbers arrive and leave as they are */
			test_add: (a, b) => a + b,
			test_half: (x) => x / 2,
			/* text is UTF-8 in the program's memory: (pointer, length) in, (pointer, room) out, the length written back */
			test_upper: (inPtr, inLen, outPtr, outSize) => rt.setString(outPtr, outSize, rt.getString(inPtr, inLen).toUpperCase()),
			/* an occam array of INTs is a pointer and a count of words */
			test_sum: (ptr, count) => rt.words(ptr, count).reduce((sum, w) => sum + w, 0),
			/* signalling events: at once (the program is running, so this only records them) and later */
			test_post: (events) => rt.event(events),
			test_post_later(events, ms) {
				const t = setTimeout(() => {
					timers.delete(t);
					rt.event(events);
				}, ms);

				timers.add(t);
			},
			/* things a plug-in should not do: the runtime has to cope */
			test_swallow(events) {
				try {
					rt.event(events);
				} catch (e) {
					/* wrong: this may be the program's exit on its way out */
				}
			},
			test_throw() {
				throw new Error('thrown by the test plug-in');
			},
			/* and something that goes wrong later, when no function of the plug-in is being called */
			test_throw_later(ms) {
				const t = setTimeout(() => {
					timers.delete(t);
					throw new Error('thrown later by the test plug-in');
				}, ms);

				timers.add(t);
			},
			/*
			 * What console.log does under node: it uses node's stream for
			 * standard output, and a pipe is non-blocking from then on,
			 * also for the runtime's own writes.
			 */
			test_stream() {
				if (typeof process !== 'undefined' && process.stdout) {
					process.stdout.write('');
				}
			},
			/* an element next to the terminal; 0 when the host has no page */
			test_element(textPtr, textLen) {
				if (!page) {
					return 0;
				}

				const button = page.document.createElement('button');

				button.textContent = rt.getString(textPtr, textLen);
				button.className = 'razor-test-button';
				button.addEventListener('click', () => {
					clicks++;
					rt.event(rt.EV.USER);
				});
				page.stage.appendChild(button);
				elements.push(button);
				return elements.length;
			},
			/* a DOM method that runs listeners before it returns */
			test_click(element) {
				if (elements[element - 1]) {
					elements[element - 1].click();
				}
			},
			test_clicks: () => clicks
		},
		/* the program is about to boot */
		start() {
			trace('start');
		},
		/* the program has ended: nothing may call it any more */
		exit(status) {
			for (const t of timers) {
				clearTimeout(t);
			}
			timers.clear();
			trace('exit ' + status);
		}
	};
};

export default RazorTestPlugin;
