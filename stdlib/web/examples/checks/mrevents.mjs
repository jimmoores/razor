/*
 *	mrevents.mjs -- an example of the SDL raster library in a browser:
 *	contrib/sdlraster/examples/mrevents.occ, compiled as it is against
 *	the sdlraster module that the web library provides.  It shows a new
 *	picture twice a second and writes its events out.
 */

import fs from 'node:fs';
import path from 'node:path';

export default async function (t) {
	const original = path.join(t.source, '..', '..', '..', 'contrib', 'sdlraster', 'examples', 'mrevents.occ');

	t.ok(fs.readFileSync(path.join(t.build, 'mrevents.occ')).equals(fs.readFileSync(original)), 'the source that was compiled is contrib/sdlraster/examples/mrevents.occ, byte for byte');

	const page = await t.open('mrevents');
	const display = '.razor-web-display', canvas = display + ' canvas';
	const expect = t.follow(page, 'Got event: ');
	/* some pixels of the canvas, with their opacity */
	const sample = () => page.evaluate(`(() => {
		const c = document.querySelector(${JSON.stringify(canvas)});
		const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;

		return [[3, 5], [320, 240], [639, 479], [100, 400], [500, 77]].map(([x, y]) => Array.from(d.subarray(4 * (y * c.width + x), 4 * (y * c.width + x) + 4)).join(','));
	})()`);
	const mouse = async (type, x, y, extra) => {
		const [px, py] = await t.at(page, canvas, x, y);

		await page.mouse(type, px, py, extra);
	};

	//{{{  the display and its pictures
	await t.wait(page, `document.querySelector(${JSON.stringify(canvas)}) !== null`, 'the display of the program in the page');
	t.equal(await page.evaluate(`document.querySelector(${JSON.stringify(display + ' .razor-web-title')}).textContent`), 'Raster events test', 'its title is the one that the program gives');
	t.equal(await page.evaluate(`(() => { const c = document.querySelector(${JSON.stringify(canvas)}); return [c.width, c.height]; })()`), [640, 480], 'its size too');

	const first = await t.until(async () => {
		const pixels = await sample();

		return pixels.every((p) => p.endsWith(',255')) ? pixels : null;
	}, 'a picture in the display');

	t.ok(true, 'a picture has been drawn: every pixel looked at is solid: ' + JSON.stringify(first));
	await t.until(async () => JSON.stringify(await sample()) !== JSON.stringify(first), 'another picture');
	t.ok(true, 'and then another one (the program paints a new one twice a second)');
	//}}}
	//{{{  events
	await page.key('a');
	await expect(['Got event: type=8 id=97 mod=0 x,y=0,0', 'Got event: type=16 id=97 mod=0 x,y=0,0'], 'a key that is typed reaches the program: pressed and released');
	await page.key('ArrowLeft', { shift: true });
	await expect(['Got event: type=8 id=276 mod=1 x,y=0,0', 'Got event: type=16 id=276 mod=1 x,y=0,0'], 'the left arrow with Shift: the symbol and the modifier of SDL');
	await mouse('mouseMoved', 320, 240);
	await t.until(async () => (await expect.lines()).slice(-1)[0] === 'Got event: type=128 id=0 mod=0 x,y=320,240', 'the place of the mouse reported');
	await expect.catchUp();
	t.ok(true, 'the mouse moved to the middle of the picture: 320, 240');
	await mouse('mousePressed', 320, 240, { button: 'left', buttons: 1, clickCount: 1 });
	await mouse('mouseReleased', 320, 240, { button: 'left', buttons: 0, clickCount: 1 });
	await expect(['Got event: type=32 id=1 mod=0 x,y=320,240', 'Got event: type=64 id=1 mod=0 x,y=320,240'], 'the left button');
	await mouse('mouseWheel', 320, 240, { deltaX: 0, deltaY: 120 });
	await expect(['Got event: type=32 id=5 mod=0 x,y=320,240', 'Got event: type=64 id=5 mod=0 x,y=320,240'], 'the wheel: button 5');
	await page.clickOn(display + ' .razor-web-close');
	await expect(['Got event: type=4 id=0 mod=0 x,y=0,0'], 'the close box: the quit event (which this program only writes out)');
	//}}}
	//{{{  the program never ends by itself: the page stops it
	t.equal(await page.evaluate('document.documentElement.dataset.razorState'), 'running', 'the program is still running');
	/* a key typed into the display, and whether its default action was prevented, as the page sees it once it has been delivered */
	await page.evaluate(`window.keysSeen = [], window.addEventListener('keydown', (e) => setTimeout(() => window.keysSeen.push([e.key, e.target === document.querySelector(${JSON.stringify(canvas)}), e.defaultPrevented])), true), true`);
	const typed = async (key) => {
		await page.evaluate(`document.querySelector(${JSON.stringify(canvas)}).focus(), true`);
		await page.key(key);
		return t.until(async () => (await page.evaluate('window.keysSeen')).find((seen) => seen[0] === key) || null, `the key ${key} as the page sees it`);
	};

	t.equal(await typed('x'), ['x', true, true], 'a key typed into the display while the program runs: the program takes it, and the browser does nothing else with it');
	await expect(['Got event: type=8 id=120 mod=0 x,y=0,0', 'Got event: type=16 id=120 mod=0 x,y=0,0'], 'the program gets it');

	const listened = await t.listeners(page, canvas);

	t.ok(listened.includes('keydown') && listened.includes('mousemove'), 'the display has the listeners of the program: ' + JSON.stringify(listened));
	await page.clickOn('.razor-stop');

	const end = await page.waitExit();

	t.equal(end.state, 'exited', 'the Stop button of the page ends a program that waits for events and pictures');
	t.equal(await t.listeners(page, canvas), [], 'the display has no listeners afterwards: everything that the program listened for has been given up');
	t.equal(await typed('b'), ['b', true, false], 'a key typed into the display afterwards is the page\'s again: its default action is not prevented');
	t.equal(page.console.filter((m) => m.type === 'warning'), [], 'nothing failed on the way');
	//}}}
	//{{{  no page, no display
	const run = t.run('mrevents');

	t.equal(run.status, 1, 'outside a browser the program is stopped when it starts its display: status 1');
	t.ok(run.stderr.startsWith('raster display: there is no web page here to show a display in'), 'with a line that says why: ' + run.stderr.split('\n')[0]);
	//}}}
}
