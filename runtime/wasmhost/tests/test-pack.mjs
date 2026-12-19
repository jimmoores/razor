/*
 *	test-pack.mjs -- tests of the packer (razor-pack.mjs), of the module
 *	convention it relies on, of the list of installed files, and of the
 *	development server (razor-serve.mjs)
 *	Copyright (C) 2026 The Razor developers
 *
 *	What a packed page does in a browser is in test-browser.mjs.
 *
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version.
 *
 *	This program is distributed in the hope that it will be useful,
 *	but WITHOUT ANY WARRANTY; without even the implied warranty of
 *	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *	GNU General Public License for more details.
 *
 *	You should have received a copy of the GNU General Public License
 *	along with this program; if not, write to the Free Software
 *	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

import assert from 'node:assert/strict';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { packageDir, stage } from './test-node.mjs';

/* the files of the host that go into every page */
const PAGE_FILES = ['razor-rt.js', 'razor-term.js', 'razor-web.js'];

//{{{  helpers
/* a fresh directory NAME in the build directory */
function freshDir(ctx, name) {
	const dir = ctx.file(name);

	fs.rmSync(dir, { recursive: true, force: true });
	fs.mkdirSync(dir, { recursive: true });
	return dir;
}

/* runs the packer; it must succeed, silently */
async function pack(ctx, args, opts = {}) {
	const r = await ctx.runNode(opts.packer || ctx.packer, args, opts);

	assert.equal(r.status, 0, `razor-pack failed: ${r.stderr}`);
	assert.equal(r.stderr, '');
	assert.equal(r.stdout, '');
	return r;
}

/* runs the packer; it must refuse with STATUS and a message that matches PATTERN */
async function refused(ctx, args, pattern, status = 1, opts = {}) {
	const r = await ctx.runNode(ctx.packer, args, opts);

	assert.equal(r.status, status, `status ${r.status}: ${r.stderr}`);
	assert.match(r.stderr, pattern);
	return r;
}

/* the parts of a packed page */
function parts(html) {
	const config = /<script type="application\/json" id="razor-config">(.*?)<\/script>/s.exec(html);
	const wasm = /<script type="application\/octet-stream" id="razor-wasm">(.*?)<\/script>/s.exec(html);
	const files = [...html.matchAll(/<script type="application\/octet-stream" class="razor-file" data-path="([^"]*)">(.*?)<\/script>/gs)];
	const code = /<script type="module">(.*?)<\/script>/s.exec(html);

	assert.ok(config && wasm && code, 'the page lacks a part');
	return {
		config: JSON.parse(config[1]),
		wasm: Buffer.from(wasm[1], 'base64'),
		files: files.map((m) => [m[1], Buffer.from(m[2], 'base64').toString()]),
		code: code[1]
	};
}

/* the plug-ins that are in the directory DIR of a host, as the host finds them by itself */
function ownPlugins(dir) {
	return fs.readdirSync(dir).filter((f) => /^razor-plugin-.*\.js$/.test(f)).sort();
}

/* the names of the plug-ins that the script of a packed page hands to the runtime, in their order */
function packedPlugins(code) {
	const list = /^\tplugins: \[(.*)\]$/m.exec(code);

	assert.ok(list, 'the page does not say which plug-ins it has');
	return [...list[1].matchAll(/\{ file: ("[^"]*"), factory: razorFile\d+ \}/g)].map((m) => JSON.parse(m[1]));
}

/* GET (or METHOD) a path from a server on this machine, exactly as it is written */
function request(port, rawPath, method = 'GET', headers = {}) {
	return new Promise((resolve, reject) => {
		const req = http.request({ host: '127.0.0.1', port, path: rawPath, method, headers }, (res) => {
			const chunks = [];

			res.on('data', (d) => chunks.push(d));
			res.on('end', () => resolve({ status: res.statusCode, headers: res.headers, body: Buffer.concat(chunks) }));
		});

		req.on('error', reject);
		req.end();
	});
}

/* a response of razor-serve, which no page may show in a frame */
function unframed(r, what) {
	assert.equal(r.headers['x-frame-options'], 'DENY', what);
	assert.equal(r.headers['content-security-policy'], "frame-ancestors 'none'", what);
	assert.equal(r.headers['x-content-type-options'], 'nosniff', what);
}

/* starts the server with ARGS; { port, origin, lines, stop () } */
async function serve(ctx, args) {
	const p = ctx.start(ctx.node, [ctx.server, '--port', '0', ...args], { stdin: 'ignore' });
	let m;

	await p.waitOut('razor-serve: open ');
	m = /razor-serve: open (http:\/\/127\.0\.0\.1:(\d+)\/\S*)/.exec(p.out());
	assert.ok(m, p.out());
	return { port: Number(m[2]), open: m[1], out: p.out, child: p.child, done: p.done };
}
//}}}

export default function register(test) {
	//{{{  the convention, the list of files
	test('the files that a browser loads have no import and one export, as the last line', (ctx) => {
		for (const name of [...PAGE_FILES, ...ownPlugins(ctx.host), 'tests/razor-plugin-test.js']) {
			const lines = fs.readFileSync(path.join(ctx.host, name), 'utf8').trimEnd().split('\n');

			assert.match(lines.at(-1), /^export default [A-Za-z_$][\w$]*;$/, name);
			lines.slice(0, -1).forEach((line, i) => {
				assert.doesNotMatch(line, /^\s*(import|export)\b/, `${name}:${i + 1}`);
			});
		}
	});
	test('FILES names every file of the host, and each of them exists', (ctx) => {
		const listed = fs.readFileSync(path.join(ctx.host, 'FILES'), 'utf8').split('\n').map((s) => s.trim()).filter((s) => s !== '' && !s.startsWith('#'));
		const present = fs.readdirSync(ctx.host).filter((f) => /^razor.*\.(js|mjs|html)$/.test(f) || f === 'package.json');

		for (const name of listed) {
			assert.ok(fs.statSync(path.join(ctx.host, name)).isFile(), name);
			assert.ok(!name.includes('/'), `${name}: the installed files are in one directory`);
		}
		for (const name of present) {
			/* the web library's plug-in is added to the list by whoever writes it */
			assert.ok(listed.includes(name) || /^razor-plugin-/.test(name), `${name} is not in FILES`);
		}
		assert.deepEqual([...listed].sort(), listed, 'FILES is in alphabetical order');
	});
	//}}}
	//{{{  the page
	test('a packed page holds the program, the host and its settings, and refers to nothing outside', async (ctx) => {
		const dir = freshDir(ctx, 'pack-basic');
		const out = path.join(dir, 'page.html'), again = path.join(dir, 'again.html');
		const args = [ctx.wasm.fake, '--title', 'Fake <1> & "Co"', '--arg', 'out:hello', '--arg=exit:3', '--env', 'GREETING=hi <there>', '--cols', '60', '--rows=10'];
		let html, p;

		await pack(ctx, [...args, '-o', out]);
		html = fs.readFileSync(out, 'utf8');
		p = parts(html);
		assert.deepEqual(p.config, { name: 'fake', title: 'Fake <1> & "Co"', args: ['out:hello', 'exit:3'], env: { GREETING: 'hi <there>' }, cols: 60, rows: 10 });
		assert.ok(p.wasm.equals(fs.readFileSync(ctx.wasm.fake)), 'the program in the page differs from the file');
		assert.deepEqual(p.files, []);
		assert.ok(html.includes('<title>Fake &lt;1&gt; &amp; &quot;Co&quot;</title>'));
		assert.ok(html.startsWith('<!DOCTYPE html>'));
		/* the three files, each as a function, and no module syntax left */
		for (const name of PAGE_FILES) {
			assert.ok(p.code.includes(`/* ${name} */`), name);
		}
		assert.doesNotMatch(p.code, /^\s*(import|export)\b/m);
		assert.match(p.code, /^return RazorRuntime;$/m);
		assert.match(p.code, /plugins: \[\]/);
		/* nothing is fetched: no address, no reference to another file */
		assert.doesNotMatch(html, /https?:\/\//);
		assert.doesNotMatch(html, /<[^>]+\s(src|href)\s*=/);
		assert.doesNotMatch(html, /razor:(note|boot)/);
		/* the same input gives the same page */
		await pack(ctx, [...args, '--output', again]);
		assert.ok(fs.readFileSync(again).equals(fs.readFileSync(out)));
	});
	test('without -o the page is written next to the program', async (ctx) => {
		const dir = freshDir(ctx, 'pack-default');

		fs.copyFileSync(ctx.wasm.fake, path.join(dir, 'prog.wasm'));
		await pack(ctx, ['prog.wasm'], { cwd: dir });
		assert.equal(parts(fs.readFileSync(path.join(dir, 'prog.html'), 'utf8')).config.title, 'prog');
	});
	test('--embed: files and directories, under the names the program will use', async (ctx) => {
		const dir = freshDir(ctx, 'pack-embed'), elsewhere = freshDir(ctx, 'pack-embed-elsewhere');
		const out = path.join(dir, 'page.html');

		fs.mkdirSync(path.join(dir, 'data', 'sub'), { recursive: true });
		fs.writeFileSync(path.join(dir, 'data', 'a.txt'), 'file a\n');
		fs.writeFileSync(path.join(dir, 'data', 'sub', 'b.txt'), 'file b\n');
		fs.writeFileSync(path.join(dir, 'c.txt'), 'file c\n');
		fs.writeFileSync(path.join(dir, 'x=y.txt'), 'file with an equals sign\n');
		fs.writeFileSync(path.join(elsewhere, 'far.bin'), Buffer.from([0, 1, 2, 255]));
		await pack(ctx, [ctx.wasm.fake, '-o', out, '--embed', 'data', '--embed', './c.txt', '--embed', 'renamed.txt=c.txt', '--embed', '/deep/dir=data/sub', '--embed', path.join(elsewhere, 'far.bin'), '--embed', '../pack-embed-elsewhere', '--embed=x=y.txt'], { cwd: dir });
		assert.deepEqual(parts(fs.readFileSync(out, 'utf8')).files, [
			['/data/a.txt', 'file a\n'],
			['/data/sub/b.txt', 'file b\n'],
			['/c.txt', 'file c\n'],
			['/renamed.txt', 'file c\n'],
			['/deep/dir/b.txt', 'file b\n'],
			['/far.bin', Buffer.from([0, 1, 2, 255]).toString()],
			['/pack-embed-elsewhere/far.bin', Buffer.from([0, 1, 2, 255]).toString()],
			['/x=y.txt', 'file with an equals sign\n']
		]);
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--embed', 'c.txt', '--embed', 'c.txt'], /^razor-pack: --embed c\.txt: there are two files for \/c\.txt\n$/, 1, { cwd: dir });
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--embed', 'nosuch.txt'], /^razor-pack: --embed nosuch\.txt: nosuch\.txt: no such file\n$/, 1, { cwd: dir });
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--embed', '../up.txt=c.txt'], /is not a name a file can have in the page\n$/, 1, { cwd: dir });
	});
	test('plug-ins go into the page only when the program needs one', async (ctx) => {
		const dir = freshDir(ctx, 'pack-plugins');
		const out = path.join(dir, 'page.html');
		let p;

		/* the ones that were named come first, then those that the host has next to it (none, or the web library's) */
		await pack(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', ctx.plugin]);
		p = parts(fs.readFileSync(out, 'utf8'));
		assert.deepEqual(packedPlugins(p.code), ['razor-plugin-test.js', ...ownPlugins(ctx.host)]);
		assert.match(p.code, /plugins: \[\{ file: "razor-plugin-test\.js", factory: razorFile3 \}/);
		assert.match(p.code, /^return RazorTestPlugin;$/m);
		await pack(ctx, [ctx.wasm.fakeplug, '-o', out], { env: { RAZOR_WASM_PLUGINS: ctx.plugin } });
		assert.deepEqual(packedPlugins(parts(fs.readFileSync(out, 'utf8')).code), ['razor-plugin-test.js', ...ownPlugins(ctx.host)]);
		/* a program that needs none gets none, whatever there is */
		await pack(ctx, [ctx.wasm.fake, '-o', out, '--plugin', ctx.plugin]);
		p = parts(fs.readFileSync(out, 'utf8'));
		assert.deepEqual(packedPlugins(p.code), []);
		assert.doesNotMatch(p.code, /razorFile3/);
		/* and nothing is put in that was not named or found */
		await pack(ctx, [ctx.wasm.fakeplug, '-o', out]);
		assert.deepEqual(packedPlugins(parts(fs.readFileSync(out, 'utf8')).code), ownPlugins(ctx.host));
	});
	test('a plug-in is packed whatever package.json lies above it, and node says nothing about that', async (ctx) => {
		const out = path.join(freshDir(ctx, 'pack-package'), 'page.html');

		for (const [kind, json] of [['untyped', '{ "name": "project" }\n'], ['commonjs', '{ "name": "project", "type": "commonjs" }\n']]) {
			const dir = packageDir(ctx, 'pack-' + kind, json);

			await pack(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', path.join(dir, 'my-plugin.js')]);
			assert.deepEqual(packedPlugins(parts(fs.readFileSync(out, 'utf8')).code), ['my-plugin.js', ...ownPlugins(ctx.host)]);
			await pack(ctx, [ctx.wasm.fakeplug, '-o', out], { env: { RAZOR_WASM_PLUGINS: path.join(dir, 'my-plugin.js') } });
			assert.deepEqual(packedPlugins(parts(fs.readFileSync(out, 'utf8')).code), ['my-plugin.js', ...ownPlugins(ctx.host)]);
			/* one that uses import.meta.url as it is loaded */
			await pack(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', path.join(dir, 'meta.js')]);
			assert.deepEqual(packedPlugins(parts(fs.readFileSync(out, 'utf8')).code), ['meta.js', ...ownPlugins(ctx.host)]);
			await refused(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', path.join(dir, 'broken.js')], /^razor-pack: plug-in .*broken\.js: Unexpected token '\)'\n$/);
		}
	});
	test('an installed host packs by itself, with the plug-ins that are next to it', async (ctx) => {
		const host = stage(ctx), dir = freshDir(ctx, 'pack-staged');
		const out = path.join(dir, 'page.html');
		let found;

		fs.copyFileSync(ctx.plugin, path.join(host, 'razor-plugin-test.js'));
		try {
			found = ownPlugins(host);
			await pack(ctx, [ctx.wasm.fakeplug, '-o', out], { packer: path.join(host, 'razor-pack.mjs') });
		} finally {
			fs.rmSync(path.join(host, 'razor-plugin-test.js'));
		}
		assert.ok(found.includes('razor-plugin-test.js'));
		assert.deepEqual(packedPlugins(parts(fs.readFileSync(out, 'utf8')).code), found);
	});
	test('a plug-in that breaks the convention is refused, with the place', async (ctx) => {
		const dir = freshDir(ctx, 'pack-convention');
		const out = path.join(dir, 'page.html');
		const good = 'const P = (rt) => ({ name: "p", imports: { test_add: (a, b) => a + b } });\n';
		const attempt = async (name, text, pattern) => {
			const file = path.join(dir, name);

			fs.writeFileSync(file, text);
			if (pattern === null) {
				await pack(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', file]);
			} else {
				await refused(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', file], pattern);
			}
		};

		await attempt('import.js', `import fs from 'node:fs';\n${good}\nexport default P;\n`, /import\.js:1: an import statement/);
		await attempt('import2.js', `${good}import {\n\tsep\n} from 'node:path';\n\nexport default P;\n`, /import2\.js:2: an import statement/);
		/* an import of a file next to it: refused by the convention, before anything is run */
		fs.writeFileSync(path.join(dir, 'helper.js'), 'throw new Error("helper.js was run");\n\nexport const ADD = 1;\n');
		await attempt('rel.js', `import { ADD } from './helper.js';\n${good}\nexport default P;\n`, /^razor-pack: .*rel\.js:1: an import statement \(a file that goes into a page cannot load another one\)\n$/);
		await attempt('export2.js', `${good}export const other = 1;\n\nexport default P;\n`, /export2\.js:2: a second export/);
		await attempt('notlast.js', `${good}\nexport default P;\nP.loaded = true;\n`, /notlast\.js: the last line must be "export default NAME;"/);
		await attempt('anonymous.js', 'export default (rt) => ({ name: "p", imports: {} });\n', /anonymous\.js: the last line must be "export default NAME;"/);
		await attempt('endscript.js', `${good}const text = "</script>";\n\nexport default P;\n`, /endscript\.js:2: the text "<\/script" cannot stand in a script inside a page/);
		await attempt('comment.js', `${good}const text = "<!-- x";\n\nexport default P;\n`, /comment\.js:2: the text "<!--" cannot stand in a script inside a page/);
		await attempt('notfunction.js', 'const P = { name: "p" };\n\nexport default P;\n', /notfunction\.js: its default export is not a function/);
		await attempt('syntax.js', 'const P = (rt) => ({ name: "p", imports: { );\n\nexport default P;\n', /^razor-pack: plug-in .*syntax\.js: /);
		/* what only looks like it is fine */
		await attempt('fine.js', `/*\n * import of nothing, export of nothing\n */\n// import x from 'y';\n${good}const importantThing = 1, exported = 2;\nconst later = () => import('./' + importantThing + exported);\n\nexport default P;\n\n`, null);
		await refused(ctx, [ctx.wasm.fakeplug, '-o', out, '--plugin', path.join(dir, 'nosuch.js')], /^razor-pack: plug-in .*nosuch\.js: no such file\n$/);
	});
	test('what is not a Razor program is not packed', async (ctx) => {
		const dir = freshDir(ctx, 'pack-refuse');
		const out = path.join(dir, 'page.html'), text = path.join(dir, 'text.wasm'), empty = path.join(dir, 'empty.wasm');

		fs.writeFileSync(text, 'this is not WebAssembly\n');
		fs.writeFileSync(empty, Uint8Array.of(0, 0x61, 0x73, 0x6d, 1, 0, 0, 0));
		await refused(ctx, [path.join(dir, 'nosuch.wasm'), '-o', out], /^razor-pack: program .*nosuch\.wasm: no such file\n$/);
		await refused(ctx, [text, '-o', out], /text\.wasm: not a WebAssembly module \(/);
		await refused(ctx, [empty, '-o', out], /empty\.wasm: not a Razor program \(it does not export razor_abi\)\n$/);
		await refused(ctx, [ctx.wasm.fakeenv, '-o', out], /fakeenv\.wasm: it imports the function env\.foreign, which no Razor host provides\n$/);
		await refused(ctx, [ctx.wasm.fake, '-o', path.join(dir, 'no', 'such', 'dir.html')], /^razor-pack: .*dir\.html: /);
		assert.equal(fs.existsSync(out), false);
	});
	test('the command line of the packer', async (ctx) => {
		const dir = freshDir(ctx, 'pack-usage');
		const out = path.join(dir, 'page.html');
		let r;

		await refused(ctx, [], /^razor-pack: no program named\nusage: razor-pack\.mjs /, 64);
		await refused(ctx, [ctx.wasm.fake, '--frobnicate'], /^razor-pack: unknown option --frobnicate\nusage: /, 64);
		await refused(ctx, [ctx.wasm.fake, ctx.wasm.fakeplug], /^razor-pack: one program at a time\n/, 64);
		await refused(ctx, [ctx.wasm.fake, '-o'], /^razor-pack: -o needs a value\n/, 64);
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--cols', 'wide'], /^razor-pack: --cols wide: not a size\n/, 64);
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--env', 'NOVALUE'], /^razor-pack: --env NOVALUE: not NAME=VALUE\n/, 64);
		r = await ctx.runNode(ctx.packer, ['--help']);
		assert.equal(r.status, 0);
		assert.match(r.stdout, /^usage: razor-pack\.mjs PROG\.wasm /);
	});
	test('--template: another page to start from', async (ctx) => {
		const dir = freshDir(ctx, 'pack-template');
		const out = path.join(dir, 'page.html'), template = path.join(dir, 'template.html'), bad = path.join(dir, 'bad.html');
		let html;

		fs.writeFileSync(template, '<!DOCTYPE html>\n<html><head><meta charset="utf-8"><title>x</title></head>\n<body><h1>My own page</h1>\n<!--razor:note-->NOTE-TO-GO<!--/razor:note-->\n<div id="razor"></div>\n<!--razor:boot-->BOOT-TO-GO<!--/razor:boot-->\n</body></html>\n');
		fs.writeFileSync(bad, '<!DOCTYPE html>\n<html><head><title>x</title></head><body><div id="razor"></div></body></html>\n');
		await pack(ctx, [ctx.wasm.fake, '-o', out, '--template', template]);
		html = fs.readFileSync(out, 'utf8');
		assert.ok(html.includes('<h1>My own page</h1>') && html.includes('<title>fake</title>'));
		assert.ok(!html.includes('NOTE-TO-GO') && !html.includes('BOOT-TO-GO'), 'a region of the template is still there');
		assert.ok(parts(html).wasm.equals(fs.readFileSync(ctx.wasm.fake)));
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--template', bad], /bad\.html: it must have exactly one region <!--razor:note--> \.\.\. <!--\/razor:note-->\n$/);
		await refused(ctx, [ctx.wasm.fake, '-o', out, '--template', path.join(dir, 'nosuch.html')], /^razor-pack: template .*nosuch\.html: no such file\n$/);
	});
	//}}}
	//{{{  the development server
	test('razor-serve: the host under /razor/, the directory under /, plug-ins listed, nothing else', async (ctx) => {
		const dir = freshDir(ctx, 'serve');
		let s, r;

		fs.copyFileSync(ctx.wasm.fake, path.join(dir, 'prog one.wasm'));
		fs.mkdirSync(path.join(dir, 'data'));
		fs.writeFileSync(path.join(dir, 'data', 'hello.txt'), 'hello\n');
		fs.writeFileSync(ctx.file('outside.txt'), 'not to be served\n');
		fs.writeFileSync(path.join(dir, '.secret'), 'not to be served\n');
		fs.mkdirSync(path.join(dir, '.hidden'));
		fs.writeFileSync(path.join(dir, '.hidden', 'config'), 'not to be served\n');
		s = await serve(ctx, ['--plugin', ctx.plugin, dir]);
		assert.equal(s.open, `http://127.0.0.1:${s.port}/`);
		assert.ok(s.out().includes(`razor-serve: serving ${dir}\n`));

		r = await request(s.port, '/');
		assert.equal(r.status, 200);
		assert.match(r.headers['content-type'], /^text\/html/);
		assert.ok(r.body.toString().includes('<a href="/razor/razor.html?wasm=/prog%20one.wasm">prog one.wasm</a>'));
		unframed(r, '/');
		r = await request(s.port, '/razor/razor.html');
		assert.equal(r.status, 200);
		assert.match(r.headers['content-type'], /^text\/html/);
		assert.equal(r.headers['cache-control'], 'no-store');
		assert.ok(r.body.equals(fs.readFileSync(path.join(ctx.host, 'razor.html'))));
		unframed(r, 'razor.html');
		for (const name of PAGE_FILES) {
			r = await request(s.port, '/razor/' + name);
			assert.equal(r.status, 200, name);
			assert.match(r.headers['content-type'], /^text\/javascript/);
			unframed(r, name);
		}
		r = await request(s.port, '/prog%20one.wasm');
		assert.equal(r.status, 200);
		assert.equal(r.headers['content-type'], 'application/wasm');
		assert.ok(r.body.equals(fs.readFileSync(ctx.wasm.fake)));
		unframed(r, 'the program');
		r = await request(s.port, '/data/hello.txt?x=1');
		assert.equal(r.body.toString(), 'hello\n');
		unframed(r, 'a file');
		r = await request(s.port, '/data/hello.txt', 'HEAD');
		assert.deepEqual([r.status, r.headers['content-length'], r.body.length], [200, '6', 0]);
		unframed(r, 'HEAD');
		/* the plug-ins: the list, and the files it names */
		r = await request(s.port, '/razor/razor-plugins.json');
		assert.deepEqual(JSON.parse(r.body.toString()), ['plugin/0/razor-plugin-test.js', ...ownPlugins(ctx.host)]);
		unframed(r, 'the list of plug-ins');
		r = await request(s.port, '/razor/plugin/0/razor-plugin-test.js');
		assert.equal(r.status, 200);
		assert.ok(r.body.equals(fs.readFileSync(ctx.plugin)));
		unframed(r, 'a plug-in');
		/* nothing else */
		for (const bad of ['/nosuch', '/data', '/data/', '/razor/', '/razor/nosuch.js', '/razor/tests/fake.c', '/razor/tests', '/razor/plugin/1/razor-plugin-test.js',
			'/../outside.txt', '/%2e%2e/outside.txt', '/data/../../outside.txt', '/data/%2e%2e/%2e%2e/outside.txt', '/..%2foutside.txt',
			'/razor/../outside.txt', '/razor/%2e%2e/%2e%2e/outside.txt', '/razor/..%2f..%2foutside.txt', '/razor/.hidden', '//etc/passwd',
			'/.secret', '/%2esecret', '/.hidden/config', '/data/../.hidden/config']) {
			r = await request(s.port, bad);
			assert.equal(r.status, 404, bad);
			assert.doesNotMatch(r.body.toString(), /not to be served/);
			unframed(r, bad);
		}
		r = await request(s.port, '/%00');
		assert.equal(r.status, 400);
		unframed(r, '400');
		/* a link is followed while it stays in the directory and leads to nothing hidden */
		fs.symlinkSync(path.join('data', 'hello.txt'), path.join(dir, 'inside.txt'));
		fs.symlinkSync('data', path.join(dir, 'more'));
		fs.symlinkSync(path.join('..', 'outside.txt'), path.join(dir, 'leaves.txt'));
		fs.symlinkSync('..', path.join(dir, 'up'));
		fs.symlinkSync('.hidden', path.join(dir, 'shown'));
		for (const good of ['/inside.txt', '/more/hello.txt']) {
			r = await request(s.port, good);
			assert.deepEqual([r.status, r.body.toString()], [200, 'hello\n'], good);
		}
		for (const bad of ['/leaves.txt', '/up/outside.txt', '/shown/config']) {
			r = await request(s.port, bad);
			assert.equal(r.status, 404, bad);
			assert.doesNotMatch(r.body.toString(), /not to be served/);
		}
		r = await request(s.port, '/data/hello.txt', 'POST');
		assert.equal(r.status, 405);
		unframed(r, '405');
		/* only this machine is served, also when another name was made to lead here */
		r = await request(s.port, '/data/hello.txt', 'GET', { Host: `elsewhere.example:${s.port}` });
		assert.equal(r.status, 403);
		assert.doesNotMatch(r.body.toString(), /hello/);
		unframed(r, '403');
		r = await request(s.port, '/data/hello.txt', 'GET', { Host: `localhost:${s.port}` });
		assert.equal(r.status, 200);
		assert.ok(s.out().includes('GET /razor/razor.html 200\n') && s.out().includes('GET /nosuch 404\n'));
		s.child.kill('SIGTERM');
		r = await s.done;
		assert.deepEqual([r.status, r.signal], [0, null]);
	});
	test('razor-serve: a program on the command line, a port that is taken, mistakes', async (ctx) => {
		const dir = freshDir(ctx, 'serve2');
		let s, r;

		fs.copyFileSync(ctx.wasm.fake, path.join(dir, 'prog.wasm'));
		s = await serve(ctx, [path.join(dir, 'prog.wasm')]);
		assert.equal(s.open, `http://127.0.0.1:${s.port}/razor/razor.html?wasm=/prog.wasm`);
		r = await request(s.port, '/razor/razor-plugins.json');
		assert.deepEqual(JSON.parse(r.body.toString()), ownPlugins(ctx.host));
		r = await ctx.runNode(ctx.server, ['--port', String(s.port), dir]);
		assert.equal(r.status, 1);
		assert.equal(r.stderr, `razor-serve: port ${s.port} is in use (say --port N; 0 picks a free one)\n`);
		s.child.kill('SIGINT');
		assert.equal((await s.done).status, 0);
		r = await ctx.runNode(ctx.server, [path.join(dir, 'nosuch')]);
		assert.equal(r.status, 1);
		assert.match(r.stderr, /^razor-serve: .*nosuch: no such file or directory\n$/);
		r = await ctx.runNode(ctx.server, ['--port', 'eighty']);
		assert.equal(r.status, 64);
		assert.match(r.stderr, /^razor-serve: --port eighty: not a port\nusage: /);
		r = await ctx.runNode(ctx.server, ['--help']);
		assert.equal(r.status, 0);
		assert.match(r.stdout, /^usage: razor-serve\.mjs /);
	});
	//}}}
}
