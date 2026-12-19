/*
 *	canvastest.mjs -- canvastest.occ in a browser: the program checks the
 *	canvas module itself, by drawing and reading back; this looks at what
 *	it says, and at the picture that it leaves from the side of the page
 */

export default async function (t) {
	const page = await t.open('canvastest');
	const text = await t.waitExit(page, 0);
	const canvas = 'canvas.razor-web-canvas';

	t.equal(text.split('\n').filter((line) => line.startsWith('FAILED')), [], 'the checks of the program that failed');
	t.ok(/canvastest: \d+ checks, 0 failed/.test(text), 'it says so: ' + text.match(/canvastest: .*/)[0]);
	t.ok(Number(text.match(/canvastest: (\d+) checks/)[1]) >= 130, 'and has made 130 checks or more');

	t.equal(await page.evaluate(`(() => { const c = document.querySelector(${JSON.stringify(canvas)}); return [c.width, c.height, c.clientWidth, c.clientHeight]; })()`),
		[64, 48, 64, 48], 'the canvas as the page has it: bitmap and size');
	t.equal(await t.pixel(page, canvas, 5, 5), '#204060', 'a pixel that the program wrote as #204060 is red 20, green 40, blue 60 to the browser');
	t.equal(await t.pixel(page, canvas, 10, 20), '#ff0028', 'a pixel of the second stripe: red, and as blue as its column says');
	t.equal(await t.pixel(page, canvas, 63, 31), '#ff00fc', 'the last pixel of that stripe');
	t.equal(await t.pixel(page, canvas, 0, 40), '#0080ff', 'a pixel of the third stripe: blue, and as green as its row says');
	t.equal(await t.pixel(page, canvas, 62, 46), '#ffcc00', 'what was drawn over the raster');
	t.equal(page.console.filter((m) => m.type === 'warning').map((m) => m.text), ['razor web: canvas.fill.rect: handle 3 is not a canvas',
		'razor web: canvas.put.raster: the rectangle is not inside the raster'], 'the two failures that the program provoked, in the console of the browser');
}
