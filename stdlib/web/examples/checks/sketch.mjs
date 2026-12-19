/*
 *	sketch.mjs -- sketch.occ in a browser: the mouse is moved, pressed
 *	and released over the canvas, the wheel is turned, and the pixels
 *	that the program has drawn are read back
 */

const PAPER = '#ffffff', BLACK = '#000000', RED = '#d02020';

export default async function (t) {
	const page = await t.open('sketch');
	const canvas = '#sketch';
	const status = () => page.evaluate(`document.querySelector('#status').textContent`);
	const frame = () => page.evaluate(`getComputedStyle(document.querySelector('#sketch')).borderTopColor`);
	const pixel = (x, y) => t.pixel(page, canvas, x, y);
	/* the mouse at the pixel (x, y) of the canvas */
	const mouse = async (type, x, y, extra) => {
		const [px, py] = await t.at(page, canvas, x, y);

		await page.mouse(type, px, py, extra);
	};
	/* a stroke with the left button through the points given */
	const stroke = async (points) => {
		await mouse('mouseMoved', points[0][0], points[0][1]);
		await mouse('mousePressed', points[0][0], points[0][1], { button: 'left', buttons: 1, clickCount: 1 });
		for (const [x, y] of points.slice(1)) {
			await mouse('mouseMoved', x, y, { button: 'left', buttons: 1 });
		}
		await mouse('mouseReleased', points[points.length - 1][0], points[points.length - 1][1], { button: 'left', buttons: 0, clickCount: 1 });
	};

	await t.wait(page, `document.querySelector('#status') !== null && document.querySelector('#status').textContent !== ''`, 'the program has made its page');
	t.equal(await status(), 'pen: black, 3 pixels wide; strokes: 0', 'the line under the canvas');
	t.equal(await page.evaluate(`(() => { const c = document.querySelector('#sketch'); return [c.width, c.height, c.clientWidth, c.clientHeight]; })()`), [480, 320, 492, 332],
		'the canvas, shown inside a padding of 6 pixels');
	t.equal([await pixel(0, 0), await pixel(479, 319)], [PAPER, PAPER], 'the paper is white from corner to corner');
	/* what the document sees of the events of the canvas afterwards */
	await page.evaluate(`document.addEventListener('contextmenu', (e) => { window.sketchMenu = e.defaultPrevented; });
		window.sketchWheels = [];
		document.addEventListener('wheel', (e) => window.sketchWheels.push(e.defaultPrevented), { passive: true })`);

	//{{{  the pointer comes onto the paper
	await page.mouse('mouseMoved', 5, 5);
	t.equal(await frame(), 'rgb(136, 136, 136)', 'the frame of the canvas while the pointer is elsewhere');
	await mouse('mouseMoved', 40, 40);
	await t.until(async () => (await frame()) === 'rgb(32, 96, 208)', 'the frame of the canvas in another colour');
	t.ok(true, 'the pointer comes onto the canvas: the frame says so');
	//}}}
	//{{{  a stroke
	await stroke([[50, 50], [80, 50], [120, 50], [150, 50]]);
	await t.until(async () => (await status()).endsWith('strokes: 1'), 'the stroke counted');
	await t.until(async () => (await pixel(150, 50)) === BLACK, 'the end of the stroke on the paper');
	t.equal([await pixel(50, 50), await pixel(65, 50), await pixel(100, 50), await pixel(135, 50), await pixel(150, 50)], [BLACK, BLACK, BLACK, BLACK, BLACK],
		'the left button held and the mouse moved: a black line through the places where it was');
	t.equal([await pixel(100, 49), await pixel(100, 51), await pixel(100, 47), await pixel(100, 53)], [BLACK, BLACK, PAPER, PAPER], 'three pixels wide');
	t.equal([await pixel(40, 50), await pixel(160, 50)], [PAPER, PAPER], 'and no longer than the stroke');
	/* the mouse moved with no button held draws nothing */
	await mouse('mouseMoved', 50, 100);
	await mouse('mouseMoved', 150, 100);
	//}}}
	//{{{  the right button: another colour, and no menu
	await mouse('mousePressed', 150, 100, { button: 'right', buttons: 2, clickCount: 1 });
	await mouse('mouseReleased', 150, 100, { button: 'right', buttons: 0, clickCount: 1 });
	await t.until(async () => (await status()).startsWith('pen: red,'), 'a red pen');
	t.equal(await status(), 'pen: red, 3 pixels wide; strokes: 1', 'the right button takes the next colour');
	t.equal(await page.evaluate('window.sketchMenu'), true, 'and the menu of the browser does not open (DOM.EF.PREVENT.DEFAULT, decided in the page)');
	t.equal(await pixel(100, 100), PAPER, 'nothing was drawn while no button was held');
	await stroke([[60, 120], [60, 200]]);
	await t.until(async () => (await pixel(60, 200)) === RED, 'the end of the red stroke on the paper');
	t.equal([await pixel(60, 120), await pixel(60, 160), await pixel(59, 160), await pixel(61, 160), await pixel(63, 160)], [RED, RED, RED, RED, PAPER], 'a red line down, drawn from two places of the mouse');
	//}}}
	//{{{  the wheel: the width of the pen
	await mouse('mouseWheel', 200, 200, { deltaX: 0, deltaY: -120 });
	await t.until(async () => (await status()).includes('5 pixels wide'), 'a pen of five pixels');
	await mouse('mouseWheel', 200, 200, { deltaX: 0, deltaY: -120 });
	await t.until(async () => (await status()).includes('7 pixels wide'), 'a pen of seven pixels');
	t.equal(await status(), 'pen: red, 7 pixels wide; strokes: 2', 'the wheel turned away from the user twice: a wider pen');
	t.equal(await page.evaluate('window.sketchWheels'), [true, true], 'and the page is not moved by it (DOM.EF.PREVENT.DEFAULT, decided in the page)');
	await stroke([[100, 250], [300, 250]]);
	await t.until(async () => (await pixel(300, 250)) === RED, 'the end of the wide stroke on the paper');
	t.equal([await pixel(200, 247), await pixel(200, 253), await pixel(200, 245), await pixel(200, 255)], [RED, RED, PAPER, PAPER], 'a line seven pixels wide');
	for (let i = 0; i < 12; i++) {
		await mouse('mouseWheel', 200, 200, { deltaX: 0, deltaY: 120 });
	}
	await t.until(async () => (await status()).includes('1 pixel wide'), 'a pen of one pixel');
	t.equal(await status(), 'pen: red, 1 pixel wide; strokes: 3', 'the wheel turned towards the user: narrower, down to one pixel and no further');
	//}}}
	//{{{  the pen stays down beyond the edge of the paper
	const [ex, ey] = await t.at(page, canvas, 479, 20);

	await mouse('mouseMoved', 400, 20);
	await mouse('mousePressed', 400, 20, { button: 'left', buttons: 1, clickCount: 1 });
	await page.mouse('mouseMoved', ex + 60, ey, { button: 'left', buttons: 1 });
	await page.mouse('mouseReleased', ex + 60, ey, { button: 'left', buttons: 0, clickCount: 1 });
	await t.until(async () => (await pixel(479, 20)) === RED, 'the stroke at the edge of the paper');
	t.equal([await pixel(410, 20), await pixel(440, 20), await pixel(479, 20)], [RED, RED, RED], 'a stroke that ends outside the canvas is drawn to its edge (DOM.EF.GRAB)');
	await t.until(async () => (await frame()) === 'rgb(136, 136, 136)', 'the frame of the canvas as at the start');
	t.ok(true, 'the pointer has left the canvas: the frame says so');
	/* released out there, the button is up for the program too */
	await mouse('mouseMoved', 300, 100);
	await mouse('mouseMoved', 350, 100);
	t.equal(await status(), 'pen: red, 1 pixel wide; strokes: 4', 'four strokes so far');
	//}}}
	//{{{  the middle button: a clean sheet
	t.equal(await pixel(325, 100), PAPER, 'the mouse moved after the button was released outside: nothing drawn');
	await mouse('mousePressed', 300, 100, { button: 'middle', buttons: 4, clickCount: 1 });
	await mouse('mouseReleased', 300, 100, { button: 'middle', buttons: 0, clickCount: 1 });
	await t.until(async () => (await status()).endsWith('strokes: 0'), 'a clean sheet');
	t.equal([await pixel(100, 50), await pixel(60, 160), await pixel(200, 250), await pixel(440, 20)], [PAPER, PAPER, PAPER, PAPER], 'the middle button: everything is white again');
	await stroke([[20, 300], [40, 300]]);
	/* (the ends of this pen are round: the last pixel of a narrow stroke is not all red) */
	await t.until(async () => (await pixel(39, 300)) === RED, 'a last stroke');
	//}}}
	//{{{  the button
	await page.clickOn('#done');

	const text = await t.waitExit(page, 0);

	t.ok(text.includes('sketch: done after 1 strokes'), 'the button ends the program, which says how many strokes are on the paper');
	t.equal(await pixel(30, 300), RED, 'the picture stays in the page');
	t.equal(await page.evaluate(`document.querySelector('#done').disabled`), true, 'the button cannot be clicked again');
	t.equal(page.console.filter((m) => m.type === 'warning'), [], 'nothing failed on the way');
	//}}}

	const run = t.run('sketch');

	t.equal([run.status, run.stdout], [0, 'sketch: there is no web page here to draw in\n'], 'outside a browser the program says that there is nothing to draw in, and ends');
}
