/*
 *	form-node.mjs -- form.occ where there is no page: it says so and ends
 */

export default async function (t) {
	const r = t.run('form');

	t.equal(r.stdout, 'form: there is no web page here (no DOM) to show a form in\n', 'what the program says under node');
	t.equal(r.stderr, '', 'nothing on the error stream');
	t.equal(r.status, 0, 'its exit status');
}
