/*
 *	rastertest.mjs -- rastertest.occ in a browser: the webraster module
 *	used as programs for rasters use it.  The pictures are read from the
 *	canvas; keys, the mouse, the wheel and the close box are worked from
 *	here, and the events that the program reports are compared
 */

/*
 * Counted in the page from its start, before anything of its own runs: for
 * every canvas the pictures that are put on it (a display shows a raster
 * that way), and the frames of the browser, which are the times that it
 * runs what waits for an animation frame with a later time than before.
 */
const COUNT = `(() => {
	const put = CanvasRenderingContext2D.prototype.putImageData;
	let last = -1;
	const frame = (time) => {
		if (time > last) {
			last = time;
			window.checkFrames++;
		}
		requestAnimationFrame(frame);
	};

	window.checkFrames = 0;
	CanvasRenderingContext2D.prototype.putImageData = function (...args) {
		this.canvas.checkPictures = (this.canvas.checkPictures || 0) + 1;
		return put.apply(this, args);
	};
	requestAnimationFrame(frame);
})()`;

export default async function (t) {
	const page = await t.open('rastertest', { before: COUNT });
	const display = '.razor-web-display', canvas = display + ' canvas';
	const pixel = (x, y) => t.pixel(page, canvas, x, y);
	const title = () => page.evaluate(`(document.querySelector(${JSON.stringify(display + ' .razor-web-title')}) || {}).textContent`);
	const size = () => page.evaluate(`(() => { const c = document.querySelector(${JSON.stringify(canvas)}); return [c.width, c.height, c.clientWidth, c.clientHeight]; })()`);
	const hasKeyboard = () => page.evaluate(`document.activeElement === document.querySelector(${JSON.stringify(canvas)})`);
	const mouse = async (type, x, y, extra) => {
		const [px, py] = await t.at(page, canvas, x, y);

		await page.mouse(type, px, py, extra);
	};
	const key = (type, name, code, more = {}) => page.send('Input.dispatchKeyEvent', { type, key: name, code, ...more });
	let text;

	//{{{  events converted by hand
	await t.waitText(page, 'simple: a display of 64 by 48');
	text = (await page.text(true)).split('\n');
	t.equal(text.filter((line) => line.startsWith('FAILED')), [], 'raster.convert.event: the conversions that are not right');
	t.equal(text.filter((line) => line.startsWith('ok ')).length, 9, 'the conversions that are');
	//}}}
	//{{{  raster.display.simple
	await t.wait(page, `document.querySelector(${JSON.stringify(canvas)}) !== null`, 'a display in the page');
	t.equal(await title(), 'A simple display', 'raster.display.simple: the title of the display');
	t.equal(await size(), [64, 48, 64, 48], 'its canvas has the size of the rasters');
	await t.until(async () => (await pixel(20, 20)) === '#204060', 'a picture in the display');
	t.equal([await pixel(8, 8), await pixel(39, 23), await pixel(40, 23), await pixel(39, 24), await pixel(7, 8), await pixel(8, 7)],
		['#204060', '#204060', '#c08040', '#c08040', '#c08040', '#c08040'],
		'the picture of the program: a block of 32 by 16, in the colours that the program wrote, and solid (rasters have nothing above their 24 bits)');
	t.equal([await pixel(0, 0), await pixel(63, 0), await pixel(0, 47), await pixel(63, 47), await pixel(1, 1)], ['#ff0000', '#ff0000', '#ff0000', '#ff0000', '#c08040'], 'the four corners of the raster are the four corners of the canvas');
	t.ok(await hasKeyboard(), 'the display has the keyboard from the start');

	/*
	 * The ring turns at the pace of the screen, whatever that is on
	 * this machine at this moment: between two pictures a frame of the
	 * browser begins.  (The frames that the first two pictures of a
	 * count waited for may have begun before it.)
	 */
	const counts = () => page.evaluate('[window.checkCanvas.checkPictures, window.checkFrames]');

	await page.evaluate(`void (window.checkCanvas = document.querySelector(${JSON.stringify(canvas)}))`);

	const [shownFirst, beganFirst] = await counts();

	await t.wait(page, `window.checkCanvas.checkPictures >= ${shownFirst + 12}`, 'the display goes on showing the pictures that come round: twelve more');

	const [shownThen, beganThen] = await counts();
	const shown = shownThen - shownFirst, began = beganThen - beganFirst;

	t.ok(shown <= began + 2, `a picture waits for the next frame of the browser, so the ring turns at the pace of the screen and not as fast as the program can paint: ${shown} pictures while the browser began ${began} frames`);
	await page.clickOn(display + ' .razor-web-close');
	await t.waitText(page, 'simple: closed after');

	const [, frames, ms] = (await page.text(true)).match(/simple: closed after (\d+) frames in (\d+) ms/);

	t.equal(await page.evaluate('window.checkCanvas.checkPictures'), Number(frames), `the close box ends a simple display, and every picture that the program painted (${frames} in ${ms} ms, it says) was shown first: the pictures put on the canvas`);
	//}}}
	//{{{  raster.display
	const expect = t.follow(page, 'ev ');

	await t.waitText(page, 'events: a display of 80 by 60');
	await t.until(async () => (await title()) === 'A display with events', 'the second display');
	t.equal(await page.evaluate(`document.querySelectorAll(${JSON.stringify(display)}).length`), 1, 'the first display is gone from the page, the second is there');
	t.equal(await size(), [80, 60, 80, 60], 'raster.display: its canvas');
	await t.until(async () => (await pixel(79, 59)) === '#00aa00', 'a picture in the second display');
	t.ok(await hasKeyboard(), 'it has the keyboard');
	await page.evaluate(`(() => {
		window.rasterSeen = [];
		for (const name of ['keydown', 'wheel', 'contextmenu']) {
			document.addEventListener(name, (e) => window.rasterSeen.push([name, e.key || '', e.defaultPrevented]), { passive: true });
		}
	})()`);

	/* keys, as SDL numbers them */
	await page.key('a');
	await expect(['ev KEYDOWN 97 0 0 0', 'ev KEYUP 97 0 0 0'], 'a key: its symbol');
	await key('rawKeyDown', 'Shift', 'ShiftLeft', { windowsVirtualKeyCode: 16, location: 1, modifiers: 8 });
	await expect(['ev KEYDOWN 304 0 0 0'], 'the left Shift key: RASTER.KEY.LSHIFT, and not yet in the modifiers');
	await page.key('A', { shift: true });
	await expect(['ev KEYDOWN 97 1 0 0', 'ev KEYUP 97 1 0 0'], 'a key with it: the symbol of the key (a, not A) and RASTER.MOD.LSHIFT');
	await key('keyUp', 'Shift', 'ShiftLeft', { windowsVirtualKeyCode: 16, location: 1 });
	await expect(['ev KEYUP 304 0 0 0'], 'the left Shift key released');
	await key('rawKeyDown', 'Shift', 'ShiftRight', { windowsVirtualKeyCode: 16, location: 2, modifiers: 8 });
	await page.key('1', { shift: true });
	await key('keyUp', 'Shift', 'ShiftRight', { windowsVirtualKeyCode: 16, location: 2 });
	await expect(['ev KEYDOWN 303 0 0 0', 'ev KEYDOWN 49 2 0 0', 'ev KEYUP 49 2 0 0', 'ev KEYUP 303 0 0 0'], 'the right Shift key and the key 1: RASTER.KEY.RSHIFT, RASTER.MOD.RSHIFT');
	await page.key('ArrowLeft');
	await page.key('F2');
	await page.key('Enter');
	await expect(['ev KEYDOWN 276 0 0 0', 'ev KEYUP 276 0 0 0', 'ev KEYDOWN 283 0 0 0', 'ev KEYUP 283 0 0 0', 'ev KEYDOWN 13 0 0 0', 'ev KEYUP 13 0 0 0'],
		'keys without a character: RASTER.KEY.LEFT, RASTER.KEY.F2, RASTER.KEY.RETURN');
	await page.key('c', { ctrl: true });
	await expect(['ev KEYDOWN 99 64 0 0', 'ev KEYUP 99 64 0 0'], 'with Control: RASTER.MOD.LCTRL');
	await key('keyDown', 'r', 'KeyR', { windowsVirtualKeyCode: 82, text: 'r' });
	await key('keyDown', 'r', 'KeyR', { windowsVirtualKeyCode: 82, text: 'r', autoRepeat: true });
	await key('keyDown', 'r', 'KeyR', { windowsVirtualKeyCode: 82, text: 'r', autoRepeat: true });
	await key('keyUp', 'r', 'KeyR', { windowsVirtualKeyCode: 82 });
	await expect(['ev KEYDOWN 114 0 0 0', 'ev KEYUP 114 0 0 0'], 'a key that is held down is reported once');
	t.equal(await page.evaluate('window.rasterSeen'),
		[['keydown', 'a', true], ['keydown', 'Shift', true], ['keydown', 'A', true], ['keydown', 'Shift', true], ['keydown', '1', true], ['keydown', 'ArrowLeft', true],
			['keydown', 'F2', false], ['keydown', 'Enter', true], ['keydown', 'c', false], ['keydown', 'r', true], ['keydown', 'r', true], ['keydown', 'r', true]],
		'what the keys would do to the page is prevented, except for the keys of the browser (function keys, keys with Control)');

	/* the mouse */
	await mouse('mouseMoved', 10, 20);
	await t.until(async () => (await expect.lines()).slice(-1)[0] === 'ev MOTION 0 0 10 20', 'the place of the mouse reported');
	await expect.catchUp();
	t.ok(true, 'the mouse moved: its place in the raster');
	await mouse('mousePressed', 10, 20, { button: 'left', buttons: 1, clickCount: 1 });
	await mouse('mouseReleased', 10, 20, { button: 'left', buttons: 0, clickCount: 1 });
	await expect(['ev BUTTONDOWN 1 0 10 20', 'ev BUTTONUP 1 0 10 20'], 'the left button: RASTER.BUTTON.LEFT');
	await mouse('mousePressed', 10, 20, { button: 'middle', buttons: 4, clickCount: 1 });
	await mouse('mouseReleased', 10, 20, { button: 'middle', buttons: 0, clickCount: 1 });
	await expect(['ev BUTTONDOWN 2 0 10 20', 'ev BUTTONUP 2 0 10 20'], 'the middle button');
	await mouse('mousePressed', 10, 20, { button: 'right', buttons: 2, clickCount: 1, modifiers: 8 });
	await mouse('mouseReleased', 10, 20, { button: 'right', buttons: 0, clickCount: 1, modifiers: 8 });
	await expect(['ev BUTTONDOWN 3 1 10 20', 'ev BUTTONUP 3 1 10 20'], 'the right button with Shift');
	await mouse('mouseWheel', 10, 20, { deltaX: 0, deltaY: -120 });
	await expect(['ev BUTTONDOWN 4 0 10 20', 'ev BUTTONUP 4 0 10 20'], 'the wheel turned away from the user: button 4 pressed and released');
	await mouse('mouseWheel', 10, 20, { deltaX: 0, deltaY: 120 });
	await expect(['ev BUTTONDOWN 5 0 10 20', 'ev BUTTONUP 5 0 10 20'], 'towards the user: button 5');
	t.equal((await page.evaluate('window.rasterSeen')).slice(12), [['contextmenu', '', true], ['wheel', '', true], ['wheel', '', true]], 'no menu of the browser for the right button, and the wheel does not move the page');
	await mouse('mousePressed', 70, 50, { button: 'left', buttons: 1, clickCount: 1 });

	const [ox, oy] = await t.at(page, canvas, 79, 50);

	await page.mouse('mouseMoved', ox + 21, oy, { button: 'left', buttons: 1 });
	await page.mouse('mouseReleased', ox + 21, oy, { button: 'left', buttons: 0, clickCount: 1 });
	await expect(['ev BUTTONDOWN 1 0 70 50', 'ev MOTION 0 0 100 50', 'ev BUTTONUP 1 0 100 50'], 'a button held: the mouse is followed beyond the edge of the display');

	/* the close box is an event like the others here */
	await page.clickOn(display + ' .razor-web-close');
	await expect(['ev QUIT 0 0 0 0'], 'the close box: RASTER.ET.QUIT, which this program does not act on');
	t.ok(await hasKeyboard(), 'the display still has the keyboard');
	t.equal(await pixel(40, 30), '#00aa00', 'and its picture');

	/* the key q makes the program shut the ring down */
	await key('keyDown', 'q', 'KeyQ', { windowsVirtualKeyCode: 81, text: 'q' });
	await expect(['ev KEYDOWN 113 0 0 0', 'ev SHUTDOWN 0 0 0 0'], 'raster.shutdown: the last event is RASTER.ET.SHUTDOWN');
	//}}}

	text = await t.waitExit(page, 0);
	t.ok(text.includes('events: the ring has been shut down') && text.includes('rastertest: 9 checks, 0 failed'), 'the display, the painter and the reporter have ended, and the program says so');
	t.equal(await page.evaluate(`document.querySelectorAll(${JSON.stringify(display)}).length`), 0, 'the display is gone from the page');
	t.equal(page.console.filter((m) => m.type === 'warning'), [], 'nothing failed on the way');

	//{{{  no page, no display
	const run = t.run('rastertest');

	t.equal(run.status, 1, 'outside a browser the program is stopped when it starts a display: status 1');
	t.ok(run.stderr.startsWith('raster display: there is no web page here to show a display in'), 'with a line on its standard error stream that says why: ' + run.stderr.split('\n')[0]);
	t.ok(run.stdout.includes('ok    an event that rasters have nothing for gets the type -1') && !run.stdout.includes('simple: closed'), 'after the part that needs no display');
	//}}}
}
