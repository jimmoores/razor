/*
 *	domtest.mjs -- domtest.occ in a browser: the program checks the dom
 *	module itself; this plays the user for its second part, and checks the
 *	lines that the program writes for the events it gets
 */

export default async function (t) {
	const page = await t.open('domtest');
	const events = async () => (await page.text(true)).split('\n').map((line) => line.trimEnd()).filter((line) => line.startsWith('e '));
	/* the program must report exactly these events next (a RegExp for a line that is not known to the letter) */
	const expect = t.follow(page, 'e ', /^e RESIZE /);
	const key = (type, name, code, more = {}) =>
		page.send('Input.dispatchKeyEvent', { type, key: name, code, windowsVirtualKeyCode: name.toUpperCase().charCodeAt(0), text: type === 'keyDown' ? name : undefined, ...more });
	const focus = (selector) => page.evaluate(`document.querySelector(${JSON.stringify(selector)}).focus()`);
	const pad = (x, y) => t.at(page, '#pad', x, y);
	const left = { button: 'left', clickCount: 1 }, right = { button: 'right', clickCount: 1, modifiers: 8 };
	let x, y;

	//{{{  the first part: the program on its own
	await t.waitText(page, 'ready for input');

	const first = (await page.text(true)).split('\n');

	t.equal(first.filter((line) => line.startsWith('FAILED')), [], 'the first part: the checks of the program that failed');
	t.ok(first.filter((line) => line.startsWith('ok ')).length >= 140, "and it made 140 of them or more");
	//}}}
	//{{{  the second part: keys
	await page.evaluate(`(() => {
		window.domtestKeys = [];
		document.addEventListener('keydown', (e) => window.domtestKeys.push([e.key, e.defaultPrevented]));
		window.domtestWheels = [];
		document.addEventListener('wheel', (e) => window.domtestWheels.push(e.defaultPrevented), { passive: true });
	})()`);
	await expect(['e FOCUS pad 0 0 0 0 0 0 0'], 'the first box has the keyboard');

	await page.send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: false });
	await t.until(async () => (await events()).includes('e RESIZE window 0 0 900 700 0 0 0'), 'the size of the window');
	t.log('ok    DOM.ET.RESIZE: the new size of the window');

	await page.key('a');
	await expect(['e KEYDOWN pad 97 0 0 0 0 0 0', 'e KEYUP pad 97 0 0 0 0 0 0'], 'a key: its character');
	await page.key('A', { shift: true });
	await expect(['e KEYDOWN pad 65 1 0 0 0 0 0', 'e KEYUP pad 65 1 0 0 0 0 0'], 'with Shift: the character that is typed, and DOM.MOD.SHIFT');
	await page.key('ArrowUp');
	await expect(['e KEYDOWN pad 1114113 0 0 0 0 0 0', 'e KEYUP pad 1114113 0 0 0 0 0 0'], 'a key without a character: DOM.KEY.UP');
	await page.key('c', { ctrl: true });
	await expect(['e KEYDOWN pad 99 2 0 0 0 0 0', 'e KEYUP pad 99 2 0 0 0 0 0'], 'with Control: DOM.MOD.CONTROL');
	await page.key('F2');
	await expect(['e KEYDOWN pad 1114370 0 0 0 0 0 0', 'e KEYUP pad 1114370 0 0 0 0 0 0'], 'a function key: DOM.KEY.F2');
	await page.key('é');
	await expect(['e KEYDOWN pad 233 0 0 0 0 0 0', 'e KEYUP pad 233 0 0 0 0 0 0'], 'a character beyond ASCII');
	await page.key('z');
	await expect(['e NAMED document 122 0 0 0 122 0 0', 'e KEYUP pad 122 0 0 0 0 0 0'],
		'DOM.EF.KEY.FILTER, DOM.EF.CAPTURE, DOM.EF.STOP.PROPAGATION: the document takes the key z, and the box does not get it');

	await focus('#pad2');
	await expect(['e BLUR pad 0 0 0 0 0 0 0'], 'the first box loses the keyboard');
	await key('keyDown', 'r', 'KeyR');
	await key('keyDown', 'r', 'KeyR', { autoRepeat: true });
	await key('keyDown', 'r', 'KeyR', { autoRepeat: true });
	await key('keyUp', 'r', 'KeyR');
	await focus('#pad');
	await expect(['e KEYDOWN pad2 114 0 0 0 0 0 0', 'e FOCUS pad 0 0 0 0 0 0 0'], 'DOM.EF.NO.REPEAT: a key that is held is reported once');
	await key('keyDown', 'r', 'KeyR');
	await key('keyDown', 'r', 'KeyR', { autoRepeat: true });
	await key('keyUp', 'r', 'KeyR');
	await expect(['e KEYDOWN pad 114 0 0 0 0 0 0', 'e KEYDOWN pad 114 16 0 0 0 0 0', 'e KEYUP pad 114 0 0 0 0 0 0'], 'without it: again, with DOM.MOD.REPEAT');
	//}}}
	//{{{  the text field
	await focus('#field');
	await expect(['e BLUR pad 0 0 0 0 0 0 0', 'e FOCUS field 0 0 0 0 0 0 0'], 'the field gets the keyboard');
	await page.type('axb');
	await expect(['e INPUT field 0 0 0 0 0 0 0', 'e NAMED field 120 0 0 0 120 0 0', 'e INPUT field 0 0 0 0 0 0 0'],
		'typing a, x, b: the field changes twice, and x is taken by the program (DOM.EF.KEY.FILTER, DOM.EF.PREVENT.DEFAULT)');
	t.equal(await page.evaluate('document.querySelector("#field").value'), 'ab', 'what the field holds');
	await focus('#pad');
	await expect(['e CHANGE field 0 0 0 0 0 0 0', 'e BLUR field 0 0 0 0 0 0 0', 'e FOCUS pad 0 0 0 0 0 0 0'], 'leaving the field: DOM.ET.CHANGE, DOM.ET.BLUR');
	//}}}
	//{{{  the mouse
	[x, y] = await pad(-10, 20);
	await page.mouse('mouseMoved', x, y);
	[x, y] = await pad(10, 20);
	await page.mouse('mouseMoved', x, y);
	await expect(['e ENTER pad 0 0 10 20 0 0 0', /^e MOVE pad 0 0 10 20 -?\d+ -?\d+ 0$/], 'the mouse comes into the box: places are counted from inside its border');
	[x, y] = await pad(30, 25);
	await page.mouse('mouseMoved', x, y);
	await expect(['e MOVE pad 0 0 30 25 20 5 0'], 'a movement: where to, and how far');
	await page.mouse('mousePressed', x, y, { ...left, buttons: 1 });
	await page.mouse('mouseReleased', x, y, { ...left, buttons: 0 });
	await expect(['e DOWN pad 0 0 30 25 0 0 1', 'e UP pad 0 0 30 25 0 0 0', 'e CLICK pad 0 0 30 25 0 0 0'], 'the left button: down, up, click');
	await page.mouse('mousePressed', x, y, { ...right, buttons: 2 });
	await page.mouse('mouseReleased', x, y, { ...right, buttons: 0 });
	await expect(['e DOWN pad 2 1 30 25 0 0 2', 'e UP pad 2 1 30 25 0 0 0'], 'the right button with Shift: button 2, DOM.MOD.SHIFT, DOM.BUTTONS.RIGHT; no menu event (DOM.EF.DISCARD)');
	t.equal(await page.evaluate('document.querySelector("#pad").dispatchEvent(new MouseEvent("contextmenu", { bubbles: true, cancelable: true }))'), false,
		'DOM.EF.PREVENT.DEFAULT: the menu of the browser is prevented (dispatchEvent says so)');
	await page.mouse('mousePressed', x, y, { ...left, buttons: 1 });
	await page.mouse('mouseReleased', x, y, { ...left, buttons: 0 });
	await page.mouse('mousePressed', x, y, { ...left, buttons: 1, clickCount: 2 });
	await page.mouse('mouseReleased', x, y, { ...left, buttons: 0, clickCount: 2 });
	await expect(['e DOWN pad 0 0 30 25 0 0 1', 'e UP pad 0 0 30 25 0 0 0', 'e CLICK pad 0 0 30 25 0 0 0', 'e DOWN pad 0 0 30 25 0 0 1',
		'e UP pad 0 0 30 25 0 0 0', 'e CLICK pad 0 0 30 25 0 0 0', 'e NAMED pad 6 0 30 25 0 0 0'], 'a double click: an event by its name (dblclick), with the place');
	await page.mouse('mouseWheel', x, y, { deltaX: 0, deltaY: 120 });
	await expect(['e WHEEL pad 0 0 30 25 0 120 0'], 'the wheel, towards the user');
	await page.mouse('mouseWheel', x, y, { deltaX: -40, deltaY: 0 });
	await expect(['e WHEEL pad 0 0 30 25 -40 0 0'], 'the wheel, sideways');
	t.equal(await page.evaluate('window.domtestWheels'), [true, true], 'the page is not moved by them (DOM.EF.PREVENT.DEFAULT, as the document sees the two events)');
	[x, y] = await pad(-10, 20);
	await page.mouse('mouseMoved', x, y);
	await expect(['e LEAVE pad 0 0 -10 20 0 0 0'], 'the mouse leaves the box');
	//}}}
	//{{{  movements that the program does not take at once
	await page.key('m');
	await expect(['e KEYDOWN pad 109 0 0 0 0 0 0'], 'the key m: the program looks away until it is told to look again');
	for (const [px, py] of [[40, 10], [50, 20], [60, 30], [70, 40]]) {
		[x, y] = await pad(px, py);
		await page.mouse('mouseMoved', x, y);
	}
	t.equal((await expect.lines()).slice(-1), ['e KEYDOWN pad 109 0 0 0 0 0 0'], 'meanwhile it takes nothing: the last event that it has reported');
	await page.evaluate('window.dispatchEvent(new Event("domtest-look"))');
	await expect(['e KEYUP pad 109 0 0 0 0 0 0', 'e ENTER pad 0 0 40 10 0 0 0', 'e MOVE pad 0 0 70 40 80 20 0'],
		'four movements meanwhile are one when it looks again: the last place, and the whole way');
	//}}}
	//{{{  canvases that the page draws larger
	/*
	 * Each shows a bitmap of 40 by 20 at twice that size, and the page
	 * draws it twice as large again: one pixel of the bitmap is four of
	 * the screen.  The place of a pixel is what the browser says.
	 */
	for (const [name, how, first] of [['scaled', 'in a box with transform: scale(2)', true], ['zoomed', 'in a box with zoom: 2', false]]) {
		const on = (x, y) => t.at(page, '#' + name, x, y);

		[x, y] = await on(3, 2);
		await page.mouse('mouseMoved', x, y);
		await expect([...(first ? [/^e LEAVE pad 0 0 -?\d+ -?\d+ 0 0 0$/] : []), new RegExp(`^e MOVE ${name} 0 0 3 2 -?\\d+ -?\\d+ 0$`)],
			`a canvas ${how}: the place in pixels of its bitmap`);
		[x, y] = await on(23, 12);
		await page.mouse('mouseMoved', x, y);
		await expect([`e MOVE ${name} 0 0 23 12 20 10 0`], 'and a movement, in pixels of the bitmap as well');
		await page.mouse('mousePressed', x, y, { ...left, buttons: 1 });
		await page.mouse('mouseReleased', x, y, { ...left, buttons: 0 });
		/* the box that has the keyboard loses it to the click */
		await expect([`e DOWN ${name} 0 0 23 12 0 0 1`, ...(first ? ['e BLUR pad 0 0 0 0 0 0 0'] : [])], 'a button pressed there');
		[x, y] = await on(0, 0);
		await page.mouse('mouseMoved', x, y);
		await expect([`e MOVE ${name} 0 0 0 0 -23 -12 0`], 'the first pixel');
		[x, y] = await on(39, 19);
		await page.mouse('mouseMoved', x, y);
		await expect([`e MOVE ${name} 0 0 39 19 39 19 0`], 'and the last');
	}
	await focus('#pad');
	await expect(['e FOCUS pad 0 0 0 0 0 0 0'], 'the first box has the keyboard again');
	//}}}
	//{{{  the end
	await page.key('Escape');
	await expect(['e KEYDOWN pad 27 0 0 0 0 0 0'], 'the Escape key');

	const text = await t.waitExit(page, 0);

	t.equal(await page.evaluate('window.domtestKeys'), [['a', true], ['A', true], ['ArrowUp', true], ['c', false], ['F2', false], ['é', true],
		['r', true], ['r', true], ['a', false], ['x', true], ['b', false], ['m', true], ['Escape', true]],
	'the keys that reached the document, and whether their default action was prevented (DOM.EF.PREVENT.DEFAULT with DOM.EF.PLAIN.KEYS; none from the second box or for z)');
	t.ok(text.includes('the field holds "ab"'), 'the program reads the field as the page has it');
	t.equal(text.split('\n').filter((line) => line.startsWith('FAILED')), [], 'the checks of the program that failed');
	t.ok(/domtest: \d+ checks, 0 failed/.test(text), 'and it says so: ' + text.match(/domtest: .*/)[0]);
	t.equal(await page.evaluate(`document.querySelector('.razor-state').textContent`), 'stopped',
		'then a function of the page that it calls (razor.stop) ends it, as the Stop button does; that is no failure of the operation (below)');
	/* a line of the console is "razor web: OPERATION: what happened" (in words of the browser that differ from one version to another) */
	t.equal(page.console.filter((m) => m.type === 'warning').map((m) => m.text.replace(/^razor web: ([^:]*): .*$/s, '$1')), ['dom.set.attribute', 'dom.get.string',
		'dom.find', 'dom.get.node', 'dom.invoke', 'dom.invoke', 'dom.call', 'dom.call', 'dom.find', 'dom.append', 'dom.invoke.numbers', 'dom.invoke', 'dom.listen',
		'dom.close.queue'], 'the failures that the program provoked are in the console of the browser, under the names of their operations');
	//}}}
}
