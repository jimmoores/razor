/*
 *	noask.mjs -- noask.occ, which uses the page without asking whether
 *	there is one: an ordinary program in a page; ended by the host, with
 *	the name of what is missing, where there is none; and ended in the
 *	middle of an operation by a page whose own function says so
 */

export default async function (t) {
	//{{{  without a page
	const r = t.run('noask');

	t.equal(r.stderr, 'razor: razor.web_add is not available in this host\n', 'under node the host says what the program wanted of it');
	t.equal(r.status, 1, 'and ends it: its exit status');
	t.equal(r.stdout, 'noask: about to use the page\n', 'at that operation: what the program wrote before it, and nothing of what comes after');
	//}}}
	//{{{  in a page
	const page = await t.open('noask');
	const text = await t.waitExit(page, 0);

	t.ok(text.includes('noask: about to use the page') && text.trimEnd().endsWith('noask: done'), 'in a page the same program runs to its end');
	t.equal(await page.evaluate(`(() => { const e = document.querySelector('#line'); return e ? e.textContent : null; })()`), 'This program did not ask whether there is a page.', 'and the page has what it made');
	t.equal(page.console.filter((m) => m.type === 'warning'), [], 'nothing failed on the way');
	//}}}
	//{{{  in a page that ends it in the middle of an operation
	/* the page's own setAttribute ends the program, through the run-time system of the host, when the program gives the element its id */
	const ending = await t.open('noask', { before: `(() => {
		const setAttribute = Element.prototype.setAttribute;

		Element.prototype.setAttribute = function (name, value) {
			if (name === 'id' && value === 'line') {
				window.razor.rt.fail(new Error('the page ends the program'));
			}
			return setAttribute.call(this, name, value);
		};
	})()` });
	const end = await ending.waitExit();

	t.equal([end.state, end.status], ['failed', 134], 'a function of the page that ends the program in the middle of an operation (razor.rt.fail): it ends there, as a failed program');
	t.ok(end.text.includes('noask: about to use the page') && end.text.includes('the page ends the program') && !end.text.includes('noask: done'),
		'with what the page said, and nothing of what comes after: ' + JSON.stringify(end.text));
	t.equal(ending.console.filter((m) => m.type === 'warning'), [], 'which is no failure of the operation (dom.set.attribute)');
	//}}}
}
