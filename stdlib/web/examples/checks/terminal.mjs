/*
 *	terminal.mjs -- terminal.occ in a browser: a program that knows
 *	nothing of web pages, in the terminal of one, with keys typed at it
 *	and its screen read; and the same program outside a browser
 */

const FIELD_COLUMN = 4, FIELD_ROW = 6, FIELD_WIDTH = 30, FIELD_HEIGHT = 8;

export default async function (t) {
	const page = await t.open('terminal');
	const rows = async () => (await t.screen(page, '#razor')).split('\n');
	/* where the marker is on the screen, as the field counts: [x, y]; all of them, to see that there is one */
	const markers = async () => {
		const found = [];

		(await rows()).forEach((row, y) => {
			for (let x = row.indexOf('@'); x >= 0; x = row.indexOf('@', x + 1)) {
				found.push([x - FIELD_COLUMN, y - FIELD_ROW]);
			}
		});
		return found;
	};
	const ticks = async () => Number(((await rows())[2].match(/^ticks\s+(\d+)$/) || [])[1]);

	await t.waitText(page, 'marker at 15, 4');

	let screen = await rows();

	t.equal(screen[0], 'A program for a terminal: the arrow keys move the marker, q ends', 'the first row of the screen (the cursor was sent to 1, 1)');
	t.equal(screen[FIELD_ROW - 1], '   +' + '-'.repeat(FIELD_WIDTH) + '+', 'the top of the field, drawn at column 4 of row 6');
	t.equal(screen[FIELD_ROW + FIELD_HEIGHT], '   +' + '-'.repeat(FIELD_WIDTH) + '+', 'its bottom, eight rows further down');
	t.equal(screen[FIELD_ROW], '   |' + ' '.repeat(FIELD_WIDTH) + '|', 'a row of it');
	t.equal(await markers(), [[15, 4]], 'the marker is in the middle of the field');

	/* the clock is another process of the program: it ticks while the program waits for keys */
	const before = await t.until(ticks, 'a number of ticks on the screen');

	await t.until(async () => (await ticks()) >= before + 2, 'two more ticks of the clock');
	t.ok(true, 'the clock ticks while nothing is typed');

	for (const key of ['ArrowRight', 'ArrowRight', 'ArrowRight', 'ArrowUp', 'ArrowUp']) {
		await page.key(key);
	}
	await t.waitText(page, 'marker at 18, 2');
	t.equal(await markers(), [[18, 2]], 'three to the right and two up: the marker has moved, and is not where it was');
	for (let i = 0; i < 5; i++) {
		await page.key('ArrowUp');
	}
	await t.waitText(page, 'marker at 18, 0');
	await page.key('ArrowLeft');
	await page.key('ArrowDown');
	await t.waitText(page, 'marker at 17, 1');
	t.equal(await markers(), [[17, 1]], 'it stops at the edge of the field, and goes on from there');
	screen = await rows();
	t.equal(screen[FIELD_ROW - 1], '   +' + '-'.repeat(FIELD_WIDTH) + '+', 'the edge is as it was');

	await page.type('a');
	await t.waitText(page, 'key      a  (97)');
	await page.type('Z');
	await t.waitText(page, 'key      Z  (90)');
	await page.key('Escape');
	await t.waitText(page, 'key      ?  (27)');
	t.ok(true, 'the Escape key alone is a key, not the start of an arrow');

	await page.type('q');

	const text = await t.waitExit(page, 0);

	t.ok(text.includes('terminal: done after 3 other keys'), 'the program says how many keys there were');
	t.equal((await rows())[18], 'terminal: done after 3 other keys', 'in row 19 of the screen');

	/* the same program from the command line: its keys from a pipe, its screen as bytes */
	const run = t.run('terminal', { input: '\x1b[C\x1b[Bkq' });
	const out = run.stdout;

	t.equal(run.status, 0, 'outside a browser the program ends with status 0');
	t.ok(out.includes('\x1b[2J'), 'it clears the screen');
	t.ok(out.includes('\x1b[1;1HA program for a terminal'), 'writes its first row');
	t.ok(out.includes('marker at 16, 5'), 'moves the marker');
	t.ok(out.includes('k  (107)'), 'shows the key');
	t.ok(out.includes('terminal: done after 1 other keys'), 'and says so at the end');
}
