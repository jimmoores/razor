/*
 *	sdltest.mjs -- an example of the SDL raster library in a browser:
 *	contrib/sdlraster/examples/sdltest.occ, compiled as it is.  It is
 *	written against the oldest interface of that library (SDLRaster,
 *	SDLEVENT), which the sdlraster module of the web library provides
 *	with the library's own compatibility layer.  It asks for the size of
 *	its display on the keyboard and writes its events to the error
 *	channel.
 */

import fs from 'node:fs';
import path from 'node:path';

export default async function (t) {
	const original = path.join(t.source, '..', '..', '..', 'contrib', 'sdlraster', 'examples', 'sdltest.occ');

	t.ok(fs.readFileSync(path.join(t.build, 'sdltest.occ')).equals(fs.readFileSync(original)), 'the source that was compiled is contrib/sdlraster/examples/sdltest.occ, byte for byte');

	const page = await t.open('sdltest');
	const display = '.razor-web-display', canvas = display + ' canvas';
	/* how many pixels of the canvas are solid, and how many of those are not black */
	const count = () => page.evaluate(`(() => {
		const c = document.querySelector(${JSON.stringify(canvas)});
		const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
		let solid = 0, lit = 0;

		for (let i = 0; i < d.length; i += 4) {
			solid += d[i + 3] === 255 ? 1 : 0;
			lit += d[i + 3] === 255 && (d[i] | d[i + 1] | d[i + 2]) !== 0 ? 1 : 0;
		}
		return [solid, lit];
	})()`);
	const mouse = async (type, x, y, extra) => {
		const [px, py] = await t.at(page, canvas, x, y);

		await page.mouse(type, px, py, extra);
	};

	//{{{  the questions of the program, in the terminal of the page
	await t.waitText(page, 'raster width?:');
	await page.type('160\n');
	await t.waitText(page, 'raster height?:');
	await page.type('100\n');
	await t.waitText(page, 'num buffers?:');
	await page.type('2\n');
	//}}}
	//{{{  the display
	await t.wait(page, `document.querySelector(${JSON.stringify(canvas)}) !== null`, 'the display of the program in the page');
	t.equal(await page.evaluate(`document.querySelector(${JSON.stringify(display + ' .razor-web-title')}).textContent`), 'test', 'its title is the one that the program gives');
	t.equal(await page.evaluate(`(() => { const c = document.querySelector(${JSON.stringify(canvas)}); return [c.width, c.height]; })()`), [160, 100], 'its size is the one that was typed');

	const first = await t.until(async () => {
		const [solid, lit] = await count();

		return solid === 160 * 100 && lit > 0 ? lit : null;
	}, 'a picture with coloured pixels in the display');

	t.ok(true, `a picture has been drawn: every pixel is solid, and ${first} are not black`);
	await t.until(async () => (await count())[1] > first + 20, 'more coloured pixels');
	t.ok(true, 'the program goes on painting: ten more pixels with every picture');
	t.equal(await page.evaluate(`document.activeElement === document.querySelector(${JSON.stringify(canvas)})`), true, 'the display has taken the keyboard from the terminal');
	//}}}
	//{{{  events, which the program writes to its error channel
	const expect = t.follow(page, '', /^(raster |num buffers|mouse motion)/);

	await expect.catchUp();
	await page.key('k');
	await expect(['key press: k', 'key release: k'], 'a key that is typed reaches the program');
	await page.key('ArrowUp');
	await expect(['key press: unicode ##00000111', 'key release: unicode ##00000111'], 'the up arrow: the symbol of SDL (273)');
	await mouse('mouseMoved', 100, 50);
	await t.until(async () => (await page.text(true)).includes('mouse motion, bs = 0, x = 100, y = 50, ks = 0'), 'the place of the mouse reported');
	t.ok(true, 'the mouse moved: mouse motion, bs = 0, x = 100, y = 50, ks = 0');
	await mouse('mousePressed', 100, 50, { button: 'left', buttons: 1, clickCount: 1 });
	await mouse('mouseReleased', 100, 50, { button: 'left', buttons: 0, clickCount: 1 });
	await expect(['button press,   b = 1, x = 100, y = 50, ks = 0', 'button release, b = 1, x = 100, y = 50, ks = 0'], 'the left button');
	//}}}
	//{{{  the close box
	await page.clickOn(display + ' .razor-web-close');
	await expect(['quit event'], 'the close box: the quit event of the old interface');
	//}}}
	//{{{  how this program ends
	/*
	 * Not well, here or anywhere else: when it has told its processes
	 * to shut down, the one that paints ends without taking the raster
	 * that the display process of the old interface (SDLRaster) holds
	 * out to it, and that process then never gets to the end of its
	 * own shutdown.  With the SDL display the run-time system reports
	 * the same deadlock when the window is closed.
	 */
	const text = await t.waitExit(page, 2);

	t.ok(text.trimEnd().endsWith('quit event\n\nKRoC: program deadlocked (no processes to run)'),
		'after the quit event the processes of the program wait for each other, as they do with the SDL display, and the run-time system says so');
	t.equal(await page.evaluate(`document.querySelector(${JSON.stringify(canvas)}) !== null`), true, 'the last picture stays in the page');
	//}}}

	//{{{  without a page
	const node = await t.run('sdltest', { input: '160\r100\r2\r' });

	t.equal(node.status, 1, 'run from the command line it is stopped');
	t.ok(node.stderr.includes('raster display: there is no web page here to show a display in (this program needs a browser)'), 'and the error stream says why: ' + JSON.stringify(node.stderr.trim().split('\n')[0]));
	//}}}
}
