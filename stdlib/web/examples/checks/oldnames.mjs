/*
 *	oldnames.mjs -- oldnames.occ in a browser: the raster display under
 *	the names of the miniraster module, which existing programs use
 */

export default async function (t) {
	const page = await t.open('oldnames');
	const display = '.razor-web-display', canvas = display + ' canvas';
	const title = () => page.evaluate(`(() => { const e = document.querySelector(${JSON.stringify(display + ' .razor-web-title')}); return e ? e.textContent : null; })()`);

	//{{{  miniraster.simple and clear.raster
	await t.waitText(page, 'oldnames: a display without events; its close box ends it');
	await t.until(async () => (await title()) === 'The first', 'the first display');
	await t.until(async () => (await t.pixel(page, canvas, 24, 16)) === '#3366cc', 'the colour that clear.raster was given, in the middle of the display');
	t.ok(true, 'miniraster.simple shows what clear.raster filled the raster with: #3366cc');
	await page.clickOn(display + ' .razor-web-close');
	//}}}
	//{{{  miniraster and miniraster.shutdown
	await t.waitText(page, 'oldnames: a display with events; a key ends it');
	await t.until(async () => (await title()) === 'The second', 'the second display');
	await t.until(async () => (await t.pixel(page, canvas, 24, 16)) === '#cc6633', 'the second colour in the middle of the display');
	t.ok(true, 'miniraster shows the second colour: #cc6633');
	await page.key('z');
	await t.waitText(page, 'oldnames: the key 122');
	//}}}

	const text = await t.waitExit(page, 0);

	t.ok(text.trimEnd().endsWith('oldnames: done'), 'miniraster.shutdown has ended the ring, and the program says that it is done');
	t.equal(await page.evaluate(`document.querySelectorAll(${JSON.stringify(display)}).length`), 0, 'both displays are gone from the page');
	t.equal(page.console.filter((m) => m.type === 'warning'), [], 'nothing failed on the way');
}
