/*
 *	terminals.mjs -- terminals.occ in a browser: the webterm module (the
 *	terminal of the page as a thing, and a second terminal with a
 *	keyboard and a screen process of its own), seen from the page
 */

export default async function (t) {
	const page = await t.open('terminals');
	const first = '#desk > .razor-term', second = '#desk > .razor-web-terminal';
	const rowsOf = async (selector) => (await t.screen(page, selector)).split('\n');
	const ticks = async () => Number((((await rowsOf(second))[0] || '').match(/^ticks of another process: (\d+)$/) || [])[1]);
	const shown = (selector) => page.evaluate(`document.querySelector(${JSON.stringify(selector)}).offsetParent !== null`);

	//{{{  the terminal of the page
	await t.waitText(page, 'the terminal of the page now has 60 columns and 14 rows');
	t.ok(/the terminal of the page has \d\d+ columns and \d\d+ rows\n/.test(await page.text(true)), 'the program has asked for the size that the terminal of the page starts with');
	t.equal(await page.evaluate('[window.razor.term.screen.cols, window.razor.term.screen.rows]'), [60, 14], 'webterm.set.size: the page has it at its new size');
	t.equal(await page.evaluate('document.title'), 'Two terminals', 'webterm.set.title: the title of the page');
	t.equal(await page.evaluate(`Array.from(document.querySelector('#desk').children, (e) => e.className.split(' ')[0])`), ['razor-term', 'razor-web-box'],
		'webterm.place: both terminals are in the element that the program made');
	//}}}
	//{{{  the second terminal
	await t.waitText(page, 'the second terminal is next to the first');

	const places = await page.evaluate(`[${JSON.stringify(first)}, ${JSON.stringify(second)}].map((s) => { const b = document.querySelector(s).getBoundingClientRect(); return [b.left, b.right, b.top]; })`);

	t.ok(places[1][0] >= places[0][1] && Math.abs(places[1][2] - places[0][2]) < 2, 'and side by side there');
	t.equal(await page.evaluate(`document.querySelector(${JSON.stringify(second + ' .razor-web-title')}).textContent`), 'The second terminal', 'webterm.set.title: the second terminal has a line for its title');
	t.equal((await rowsOf(second)).length, 6, 'webterm.open: it has the six rows asked for');
	t.equal(await page.evaluate(`getComputedStyle(document.querySelector(${JSON.stringify(second)})).paddingLeft`), '6px', 'webterm.node: its element takes a style');

	const before = await t.until(ticks, 'the clock in the second terminal');

	await t.until(async () => (await ticks()) >= before + 2, 'two more ticks there');
	t.ok(true, 'webterm.screen: another process of the program writes to it, in its first row');
	//}}}
	//{{{  its keyboard
	await page.clickOn(second + ' .razor-term');
	await page.type('oh');
	await t.waitText(page, 'typed into the second terminal: 104');
	t.equal((await rowsOf(second))[2], 'oh', 'webterm.keyboard: what is typed into the second terminal reaches the program, which shows it in the third row there');
	t.ok((await page.text(true)).includes('typed into the second terminal: 111'), 'and reports it in the first');
	t.ok(await shown(second), 'the keys of the second terminal are not the commands of the first (h has not hidden it)');
	//}}}
	//{{{  hidden and shown
	await page.clickOn(first);
	await page.type('h');
	await t.waitText(page, 'the second terminal is hidden');
	t.ok(!(await shown(second)), 'webterm.hide: it is not to be seen');
	await page.type('s');
	await t.waitText(page, 'the second terminal is shown');
	t.ok(await shown(second), 'webterm.show: it is back');
	t.equal((await rowsOf(second))[2], 'oh', 'with what it had');
	t.equal((await rowsOf(second))[3], 'written while hidden', 'and with what was written to it meanwhile');
	//}}}
	//{{{  sizes
	await page.type('n');
	await t.waitText(page, 'the second terminal now has 28 columns and 4 rows');
	/* (a terminal brings its part of the page up to date when the browser next paints) */
	await t.until(async () => (await rowsOf(second)).length === 4, 'the second terminal with four rows');
	t.ok(true, 'webterm.set.size, webterm.listen: the second terminal is smaller, and the program was told');
	await page.type('w');
	await t.waitText(page, 'the second terminal now has 36 columns and 6 rows');
	await t.until(async () => (await rowsOf(second)).length === 6, 'the second terminal with six rows');

	const resized = await t.until(ticks, 'the clock in the second terminal');

	await t.until(async () => (await ticks()) > resized, 'another tick there');
	t.ok(true, 'and larger again, and written to as before');
	/* somebody else changes the size of the terminal of the page */
	await page.evaluate('window.razor.term.resize(70, 10)');
	await t.waitText(page, 'the terminal of the page now has 70 columns and 10 rows');
	t.ok(true, 'webterm.listen: a change that the page makes is reported too');
	await page.type('?');
	await t.waitText(page, 'sizes: 70 by 10 and 36 by 6');
	t.ok(true, 'webterm.get.size: the sizes of both, as they are now');
	//}}}
	//{{{  the end
	await page.type('q');

	const text = await t.waitExit(page, 0);

	t.ok(text.includes('terminals: done'), 'the keyboard process, the screen process, the clock and the pump have all ended');
	t.equal(await page.evaluate(`document.querySelector(${JSON.stringify(second)})`), null, 'webterm.close: the second terminal is gone from the page');
	//}}}
	//{{{  terminals that are not the program's own
	t.ok(text.includes('the closed terminal, screen and keyboard: 0 failures\n'),
		'a screen process and a keyboard process of the terminal that the program has closed: what is written is dropped, the keyboard process ends, and neither is a failure');
	t.ok(text.includes('webterm.screen, not its own: 3 failures\n'), 'webterm.screen with TERMINAL.DEFAULT, TERMINAL.NULL and a terminal that was never made: a failure each');
	t.ok(text.includes('webterm.keyboard, not its own: 3 failures\n'), 'webterm.keyboard: so is that');
	t.ok(text.includes('webterm.close, not its own: 3 failures\n'), 'webterm.close: and that');
	t.equal(page.console.filter((m) => m.type === 'warning').map((m) => m.text), [
		'razor web: webterm.screen: TERMINAL.DEFAULT is written to by the screen channel of the program, not by webterm.screen',
		'razor web: webterm.screen: TERMINAL.NULL is not an open terminal',
		'razor web: webterm.screen: 99 is not an open terminal',
		'razor web: webterm.keyboard: the keys of TERMINAL.DEFAULT come on the keyboard channel of the program, not from webterm.keyboard',
		'razor web: webterm.keyboard: TERMINAL.NULL is not an open terminal',
		'razor web: webterm.keyboard: 99 is not an open terminal',
		'razor web: webterm.close: TERMINAL.DEFAULT cannot be closed',
		'razor web: webterm.close: TERMINAL.NULL is not an open terminal',
		'razor web: webterm.close: 99 is not an open terminal'
	], 'the console of the browser says what they were, and nothing else failed on the way (closing a terminal whose keyboard process waits is none)');
	//}}}
	//{{{  from the command line
	const run = t.run('terminals');

	t.equal([run.status, run.stdout], [0, 'terminals: there is no web page here, and so no terminals to open\n'], 'outside a browser the program says that there are no terminals to open, and ends');
	//}}}
}
