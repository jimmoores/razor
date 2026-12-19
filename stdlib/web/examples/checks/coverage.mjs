/*
 *	coverage.mjs -- every operation of the web library is used by a
 *	program of this directory: each PROC and FUNCTION that the modules
 *	dom, canvas, webterm and webraster declare for programs (those that
 *	their documentation does not mark as private) must be called in the
 *	source of at least one program here, where a check runs it.
 *
 *	And the library's documentation (docs/wasm-web.md) is complete: it
 *	gives every one of those operations with the parameters that the
 *	source gives it, and names every type, constant and protocol of the
 *	include files and every function that the library imports.
 */

import fs from 'node:fs';
import path from 'node:path';

const MODULES = ['dom', 'canvas', 'webterm', 'webraster'];
/* programs that the build takes from the SDL raster library as they are */
const BORROWED = ['mrevents.occ', 'sdltest.occ'];

/* a line of occam without its comment (-- outside a string or a character) */
function code(line) {
	let quote = null;

	for (let i = 0; i < line.length; i++) {
		const c = line[i];

		if (quote !== null) {
			if (c === '*') {
				i++;
			} else if (c === quote) {
				quote = null;
			}
		} else if (c === '"' || c === '\'') {
			quote = c;
		} else if (c === '-' && line[i + 1] === '-') {
			return line.slice(0, i);
		}
	}
	return line;
}

/* text with every run of blanks and line ends as one blank */
const flat = (text) => text.replace(/\s+/g, ' ').trim();

/* what a library source declares at its outermost level: [{ name, signature, isPrivate }] */
function declarations(file) {
	const lines = fs.readFileSync(file, 'utf8').split('\n');
	const found = [];
	let comment = [];

	for (let i = 0; i < lines.length; i++) {
		const line = lines[i];
		const m = /^(?:PROC|[A-Z0-9]+(?:\s*,\s*[A-Z0-9]+)*\s+FUNCTION)\s+([A-Za-z][A-Za-z0-9.]*)/.exec(line);

		if (m) {
			/* the heading of the declaration: up to the bracket that closes its parameters */
			let signature = line;

			for (let j = i + 1; (signature.match(/\(/g) || []).length > (signature.match(/\)/g) || []).length; j++) {
				signature += '\n' + lines[j];
			}
			found.push({ name: m[1], signature: flat(signature), isPrivate: comment.some((c) => c.includes('@private')) });
		}
		/* the comment of a declaration is the block of comment lines straight above it */
		comment = line.startsWith('--') && !line.startsWith('--{{{') && !line.startsWith('--}}}') ? [...comment, line] : [];
	}
	return found;
}

/* the names that an include file gives to programs: types, constants, protocols and their tags */
function names(file) {
	const found = [];
	let protocol = false;

	for (const line of fs.readFileSync(file, 'utf8').split('\n')) {
		const m = /^(?:VAL\s+.*?\s|DATA TYPE\s+|PROTOCOL\s+)([A-Za-z][A-Za-z0-9.]*)(?:\s+IS\s.*)?:?\s*(?:--.*)?$/.exec(line);
		const tag = /^\s+([a-z][a-z0-9.]*)(?:;.*)?$/.exec(code(line));

		if (m) {
			found.push(m[1]);
			protocol = line.startsWith('PROTOCOL');
		} else if (line === ':') {
			protocol = false;
		} else if (protocol && tag) {
			found.push(tag[1]);
		}
	}
	return found;
}

export default async function (t) {
	const libsrc = path.join(t.source, '..', 'libsrc');
	const borrowed = path.join(t.source, '..', '..', '..', 'contrib', 'sdlraster', 'examples');
	const programs = [
		...fs.readdirSync(t.source).filter((name) => name.endsWith('.occ')).sort().map((name) => path.join(t.source, name)),
		...BORROWED.map((name) => path.join(borrowed, name))
	];
	const sources = programs.map((file) => ({
		name: path.basename(file),
		text: fs.readFileSync(file, 'utf8').split('\n').map(code).join('\n')
	}));
	const checks = fs.readdirSync(path.join(t.source, 'checks')).map((name) => fs.readFileSync(path.join(t.source, 'checks', name), 'utf8'));

	/* a program counts only if a check runs it: in a page, or from the command line */
	for (const source of sources) {
		const program = JSON.stringify(path.basename(source.name, '.occ')).replace(/"/g, '\'');

		t.ok(checks.some((text) => text.includes(`t.open(${program})`) || text.includes(`t.run(${program}`)), `a check runs ${source.name}`);
	}
	for (const module of MODULES) {
		const all = declarations(path.join(libsrc, module + '.occ'));
		const open = all.filter((d) => !d.isPrivate);
		const unused = [];

		t.ok(open.length > 0, `${module}.occ declares ${open.length} operations for programs (and ${all.length - open.length} for itself)`);
		for (const d of open) {
			const name = d.name.replace(/\./g, '\\.');
			const used = sources.filter((s) => new RegExp(`(^|[^A-Za-z0-9.])${name}\\s*\\(`).test(s.text)).map((s) => s.name);

			if (used.length === 0) {
				unused.push(d.name);
			}
		}
		t.equal(unused, [], `operations of ${module} that no program here calls`);
	}

	//{{{  the documentation
	const file = path.join(t.source, '..', '..', '..', 'docs', 'wasm-web.md');

	t.ok(fs.existsSync(file), 'the documentation of the library is there: docs/wasm-web.md');

	const doc = fs.readFileSync(file, 'utf8');
	const flatDoc = flat(doc);
	const named = (name) => new RegExp(`(^|[^A-Za-z0-9.])${name.replace(/\./g, '\\.')}($|[^A-Za-z0-9]|\\.[^A-Za-z0-9])`).test(doc);

	for (const module of MODULES) {
		const open = declarations(path.join(libsrc, module + '.occ')).filter((d) => !d.isPrivate);

		t.equal(open.filter((d) => !doc.includes(`#### \`${d.name}\``)).map((d) => d.name), [], `operations of ${module} that the documentation has no section for`);
		t.equal(open.filter((d) => !flatDoc.includes(d.signature)).map((d) => d.signature), [], `operations of ${module} that the documentation gives with other parameters than the source`);
	}
	for (const include of fs.readdirSync(libsrc).filter((name) => name.endsWith('.inc')).sort()) {
		const all = names(path.join(libsrc, include));

		t.ok(all.length > 0, `${include} gives programs ${all.length} names`);
		t.equal(all.filter((name) => !named(name)), [], `names of ${include} that the documentation does not have`);
	}

	const imported = Array.from(fs.readFileSync(path.join(libsrc, 'web.h'), 'utf8').matchAll(/WEB_IMPORT \("([a-z_]+)"\)/g), (m) => m[1]);

	t.ok(imported.length > 0, `the library imports ${imported.length} functions of the host`);
	t.equal(imported.filter((name) => !doc.includes(`| \`${name}\` |`)), [], 'imports that the documentation does not list');
	//}}}
}
