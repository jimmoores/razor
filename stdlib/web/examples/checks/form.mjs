/*
 *	form.mjs -- the form of form.occ in a browser: typing into the field,
 *	the tick box, the buttons, and what the program makes of them
 */

const text = (selector) => `document.querySelector(${JSON.stringify(selector)}).textContent`;
/*
 * Counted in the page from its start, before anything of its own runs: what
 * the page does by itself, which is every callback of a timer, of an
 * animation frame or of an idle period that runs, and every message that
 * is posted to a port (the host of a program plans its turns that way).
 */
const COUNT = `(() => {
	const counted = (fn) => (typeof fn !== 'function' ? fn : function (...args) {
		window.checkWork++;
		return fn.apply(this, args);
	});
	const post = MessagePort.prototype.postMessage;

	window.checkWork = 0;
	for (const name of ['setTimeout', 'setInterval', 'requestAnimationFrame', 'requestIdleCallback']) {
		const original = window[name];

		if (typeof original === 'function') {
			window[name] = (fn, ...rest) => original.call(window, counted(fn), ...rest);
		}
	}
	MessagePort.prototype.postMessage = function (...args) {
		window.checkWork++;
		return post.apply(this, args);
	};
})()`;

export default async function (t) {
	const page = await t.open('form', { before: COUNT });

	await t.wait(page, 'document.querySelector("#form #name") !== null && document.activeElement === document.querySelector("#name")',
		'the program has built the form, and its text field has the keyboard');
	t.equal(await page.evaluate('Array.from(document.querySelectorAll("#form input, #form button"), (e) => e.id + ":" + e.type)'),
		['name:text', 'shout:checkbox', 'greet:button', 'done:button'], 'the elements of the form');

	await page.type('occam');
	await t.wait(page, `${text('#count')} === "5"`, 'the program counts the characters as they are typed');
	await page.clickOn('#greet');
	await t.wait(page, `${text('#greeting')} === "Hello, occam!"`, 'a click on the first button: a greeting by the name in the field');

	/*
	 * Nothing is typed or clicked now: every process of the program
	 * waits for an event.  What the click set going comes to an end
	 * (how soon depends on the machine); from then on nothing may run.
	 */
	const work = () => page.evaluate('[window.razor.rt.stats.runs, window.checkWork]');
	let before, after;

	await t.until(async () => {
		before = await work();
		await t.sleep(1000);
		after = await work();
		return after[0] === before[0] && after[1] === before[1];
	}, 'a second in which the program is not run and the page does nothing');
	before = after;

	const busy = await t.busy(page, 1000);

	after = await work();
	t.equal(after[0] - before[0], 0, 'a program whose processes all wait for events is not run while nothing happens: times it ran in one second');
	t.equal(after[1] - before[1], 0, 'and the page does nothing by itself: callbacks of its timers and animation frames that ran in that second, and messages that it posted');
	t.log(`      (the browser's own tasks for the page took ${busy} ms of that second)`);

	await page.clickOn('#shout');
	await page.clickOn('#name');
	await page.type('-pi');
	await page.key('Enter');
	await t.wait(page, `${text('#greeting')} === "HELLO, OCCAM-PI!"`, 'the Enter key in the field: a greeting in capitals, as the box is ticked');
	t.equal(await page.evaluate(text('#count')), '8', 'the count');

	await page.clickOn('#done');
	t.equal((await t.waitExit(page, 0)).split('\n').map((line) => line.trimEnd()).filter((line) => line !== ''),
		['Hello, occam!', 'HELLO, OCCAM-PI!', 'form: done'], 'what the program wrote to its terminal: one line for each greeting, none for the other keys');
	t.equal(await page.evaluate('Array.from(document.querySelectorAll("#form input, #form button"), (e) => e.disabled)'),
		[true, true, true, true], 'the form is switched off');
	t.equal(await page.evaluate(text('#greeting')), 'Goodbye.', 'the last text');
}
