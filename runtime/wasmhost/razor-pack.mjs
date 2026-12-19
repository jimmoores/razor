#!/usr/bin/env node
/*
 *	razor-pack.mjs -- make one self-contained page of a Razor WebAssembly
 *	program
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node razor-pack.mjs PROG.wasm [-o PAGE.html] [--title TEXT]
 *	           [--embed [NAME=]FILE]... [--plugin FILE]...
 *	           [--arg ARGUMENT]... [--env NAME=VALUE]...
 *	           [--cols N] [--rows N] [--template FILE]
 *
 *	The page holds the host (razor-rt.js, razor-term.js, razor-web.js and
 *	the plug-ins the program needs), the program and the embedded files,
 *	and needs nothing else: it also works when it is opened from a file,
 *	where a browser lets a page load nothing at all.  That is why the
 *	host's files follow one convention (no import statement, and one
 *	export as the last line, "export default NAME;"): here each of them
 *	becomes a function that returns NAME, in a single script.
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

import fs from 'node:fs';
import path from 'node:path';
import RazorRuntime from './razor-rt.js';
import { HOST_DIR, importPlugin, needsPlugins, pluginFiles } from './razor-nodelib.mjs';

//{{{  constants
const USAGE = `usage: razor-pack.mjs PROG.wasm [-o PAGE.html] [--title TEXT]
           [--embed [NAME=]FILE]... [--plugin FILE]...
           [--arg ARGUMENT]... [--env NAME=VALUE]...
           [--cols N] [--rows N] [--template FILE]

  -o PAGE.html         the page to write (default: PROG.html next to PROG.wasm)
  --title TEXT         the title of the page (default: the program's name)
  --embed FILE         a file (or a directory with everything in it) that the
                       program can open, read-only.  A relative FILE keeps its
                       name; of any other only the last part is kept.
  --embed NAME=FILE    the same under the name NAME
  --plugin FILE        a plug-in to put into the page; the files named in
                       RAZOR_WASM_PLUGINS and razor-plugin-*.js next to this
                       program are put in as well.  None when the program
                       needs no plug-in.
  --arg ARGUMENT       an argument for the program
  --env NAME=VALUE     an environment variable for the program
  --cols N, --rows N   the size of the terminal (default 80 x 25)
  --template FILE      the page to start from (default: razor.html next to
                       this program)
`;

const STATUS_USAGE = 64;

/* the host's own files that every page gets, in the order of loading */
const HOST_FILES = ['razor-rt.js', 'razor-term.js', 'razor-web.js'];
//}}}
//{{{  class PackError
/* something the user has to put right; the message says what */
class PackError extends Error {
}
//}}}
//{{{  text helpers
const escapeHtml = (text) => String(text).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

/* JSON that can stand inside a script element */
const scriptJson = (value) => JSON.stringify(value).replace(/</g, '\\u003c');

/* base64 in lines, so that the page stays a text file that tools can handle */
const base64 = (bytes) => Buffer.from(bytes).toString('base64').replace(/.{1,76}/g, '$&\n');

function readFile(file, what) {
	try {
		return fs.readFileSync(file);
	} catch (e) {
		throw new PackError(`${what} ${file}: ${e.code === 'ENOENT' ? 'no such file' : e.message}`);
	}
}
//}}}
//{{{  function functionBody(file, text)
/*
 *	The text of a file that follows the convention, as the body of a
 *	function that returns what the file exports.  The checks are made
 *	line by line: what looks like an import or a second export at the
 *	start of a line is refused even inside a comment or a string.
 */
function functionBody(file, text) {
	const lines = text.replace(/\r\n?/g, '\n').split('\n');
	let last;

	while (lines.length > 0 && lines[lines.length - 1].trim() === '') {
		lines.pop();
	}
	last = lines.length > 0 ? /^export\s+default\s+([A-Za-z_$][\w$]*)\s*;?\s*$/.exec(lines[lines.length - 1]) : null;
	if (last === null) {
		throw new PackError(`${file}: the last line must be "export default NAME;" (a file that goes into a page has exactly this one export)`);
	}
	lines.pop();
	lines.forEach((line, i) => {
		const where = `${file}:${i + 1}`;

		if (/^\s*import(?:\s+[\w$]|\s*[*{'"]|\s*$)/.test(line)) {
			throw new PackError(`${where}: an import statement (a file that goes into a page cannot load another one)`);
		}
		if (/^\s*export\b/.test(line)) {
			throw new PackError(`${where}: a second export (a file that goes into a page has one, "export default NAME;" as its last line)`);
		}
		/* either would end the script element in the middle of the file, or hide the rest of the page */
		if (/<\/script/i.test(line)) {
			throw new PackError(`${where}: the text "</script" cannot stand in a script inside a page; write it in two pieces ('</' + 'script')`);
		}
		if (/<!--/.test(line)) {
			throw new PackError(`${where}: the text "<!--" cannot stand in a script inside a page; write it in two pieces ('<!' + '--')`);
		}
	});
	return lines.join('\n') + `\nreturn ${last[1]};\n`;
}
//}}}
//{{{  function embed(spec, files)
/*
 *	Adds what an --embed option names to FILES (a Map from the path in
 *	the page to the bytes).
 */
function embed(spec, files) {
	let name = null, source = spec;
	const eq = spec.indexOf('=');

	if (eq > 0 && !fs.existsSync(spec)) {
		name = spec.slice(0, eq);
		source = spec.slice(eq + 1);
	}
	if (name === null) {
		const parts = source.split(/[\\/]+/).filter((s) => s !== '' && s !== '.');

		/* where the program would find a relative name natively; a name from elsewhere says nothing in a page */
		name = path.isAbsolute(source) || parts.includes('..') ? path.basename(path.resolve(source)) : parts.join('/');
	}

	const add = (target, file) => {
		const parts = target.split('/').filter((s) => s !== '' && s !== '.');
		let stat;

		try {
			stat = fs.statSync(file);
		} catch (e) {
			throw new PackError(`--embed ${spec}: ${file}: ${e.code === 'ENOENT' ? 'no such file' : e.message}`);
		}
		if (parts.includes('..') || (parts.length === 0 && !stat.isDirectory())) {
			throw new PackError(`--embed ${spec}: "${target}" is not a name a file can have in the page`);
		}
		if (stat.isDirectory()) {
			for (const entry of fs.readdirSync(file).sort()) {
				add(parts.concat(entry).join('/'), path.join(file, entry));
			}
		} else {
			const key = '/' + parts.join('/');

			if (files.has(key)) {
				throw new PackError(`--embed ${spec}: there are two files for ${key}`);
			}
			files.set(key, readFile(file, '--embed'));
		}
	};

	add(name, source);
}
//}}}
//{{{  async function pack(options)
/*
 *	Returns the text of the page.  options: wasm (file name), title,
 *	template, embeds, plugins (--plugin files), args, env, cols, rows.
 */
async function pack(options) {
	const name = path.basename(options.wasm).replace(/\.wasm$/, '');
	const bytes = readFile(options.wasm, 'program');
	const files = new Map();
	const scripts = [];
	let module, template, plugins = [];

	//{{{  the program
	try {
		module = await WebAssembly.compile(bytes);
		RazorRuntime.inspect(module);
	} catch (e) {
		throw new PackError(`${options.wasm}: ${e instanceof RazorRuntime.LoadError ? e.message : 'not a WebAssembly module (' + e.message + ')'}`);
	}
	//}}}
	//{{{  the scripts
	for (const file of HOST_FILES) {
		scripts.push({ label: file, body: functionBody(file, readFile(path.join(HOST_DIR, file), 'host file').toString('utf8')) });
	}
	if (needsPlugins(module)) {
		try {
			plugins = pluginFiles(options.plugins);
		} catch (e) {
			throw new PackError(e.message);
		}
	}
	for (const plugin of plugins) {
		/* the convention first: a file that breaks it is not run (nor would be what it imports) */
		const body = functionBody(plugin.name, readFile(plugin.file, 'plug-in').toString('utf8'));
		let factory;

		/* a plug-in is also loaded when the program runs under node, so this has to work, and it finds mistakes now */
		try {
			factory = await importPlugin(plugin.file);
		} catch (e) {
			throw new PackError(`plug-in ${plugin.name}: ${e.message}`);
		}
		if (typeof factory !== 'function') {
			throw new PackError(`plug-in ${plugin.name}: its default export is not a function`);
		}
		scripts.push({ label: path.basename(plugin.file), plugin: true, body });
	}
	//}}}
	for (const spec of options.embeds) {
		embed(spec, files);
	}

	//{{{  the page
	const templateFile = options.template || path.join(HOST_DIR, 'razor.html');
	const region = (text, mark, replacement) => {
		const open = `<!--razor:${mark}-->`, close = `<!--/razor:${mark}-->`;
		const from = text.indexOf(open), to = text.indexOf(close);

		if (from < 0 || to < from || text.indexOf(open, from + 1) >= 0) {
			throw new PackError(`template ${templateFile}: it must have exactly one region ${open} ... ${close}`);
		}
		return text.slice(0, from) + replacement + text.slice(to + close.length);
	};
	const config = { name, title: options.title || name, args: options.args, env: options.env, cols: options.cols, rows: options.rows };
	const parts = [];

	template = readFile(templateFile, 'template').toString('utf8');
	if (!/<title>[^<]*<\/title>/.test(template) || !/\bid="razor"/.test(template)) {
		throw new PackError(`template ${templateFile}: it must have a title element and an element with the id "razor"`);
	}
	template = template.replace(/<title>[^<]*<\/title>/, () => `<title>${escapeHtml(config.title)}</title>`);
	template = region(template, 'note', `<!-- ${config.title.replace(/--+/g, '-')}: a Razor WebAssembly program and its host in one page, written by razor-pack.mjs. The page loads nothing else and works from anywhere, also when it is opened from a file. The host (the script at the end) is free software under the GNU General Public License, version 2 or later. -->`);

	parts.push(`<script type="application/json" id="razor-config">${scriptJson(config)}</script>`);
	parts.push(`<script type="application/octet-stream" id="razor-wasm">\n${base64(bytes)}</script>`);
	for (const [file, data] of files) {
		parts.push(`<script type="application/octet-stream" class="razor-file" data-path="${escapeHtml(file)}">\n${base64(data)}</script>`);
	}
	/* an ordinary script first: it can say what is wrong when the big one does not even start */
	parts.push(`<script>
	addEventListener('error', (event) => {
		const root = document.getElementById('razor');

		if (root && !root.firstChild) {
			root.textContent = 'razor: ' + event.message;
			document.documentElement.dataset.razorState = 'failed';
		}
	});
</script>`);
	parts.push('<script type="module">\n' + scripts.map((s, i) => `/* ${s.label} */\nconst razorFile${i} = await (async () => {\n${s.body}})();\n`).join('\n') + `
razorFile2.boot({
	runtime: razorFile0,
	Terminal: razorFile1,
	root: document.getElementById('razor'),
	config: document.getElementById('razor-config'),
	wasm: document.getElementById('razor-wasm'),
	fileElements: document.querySelectorAll('script.razor-file'),
	plugins: [${scripts.map((s, i) => (s.plugin ? `{ file: ${scriptJson(s.label)}, factory: razorFile${i} }` : null)).filter((s) => s !== null).join(', ')}]
});
</script>`);
	return region(template, 'boot', parts.join('\n'));
	//}}}
}
//}}}
//{{{  main
async function main(argv) {
	const options = { wasm: null, output: null, title: null, template: null, embeds: [], plugins: [], args: [], env: {}, cols: 80, rows: 25 };
	const fail = (text) => {
		process.stderr.write(`razor-pack: ${text}\n${USAGE}`);
		process.exit(STATUS_USAGE);
	};

	//{{{  command line
	for (let i = 0; i < argv.length; i++) {
		let a = argv[i], value = null;
		const eq = a.startsWith('--') ? a.indexOf('=') : -1;
		const need = () => {
			if (value === null) {
				if (++i >= argv.length) {
					fail(`${a} needs a value`);
				}
				value = argv[i];
			}
			return value;
		};
		const number = () => {
			const n = Number(need());

			if (!Number.isInteger(n) || n < 2 || n > 1000) {
				fail(`${a} ${value}: not a size`);
			}
			return n;
		};

		if (eq > 0) {
			value = a.slice(eq + 1);
			a = a.slice(0, eq);
		}
		switch (a) {
		case '-o':
		case '--output':
			options.output = need();
			break;
		case '--title':
			options.title = need();
			break;
		case '--template':
			options.template = need();
			break;
		case '--embed':
			options.embeds.push(need());
			break;
		case '--plugin':
			options.plugins.push(need());
			break;
		case '--arg':
			options.args.push(need());
			break;
		case '--env': {
			const pair = need(), at = pair.indexOf('=');

			if (at <= 0) {
				fail(`--env ${pair}: not NAME=VALUE`);
			}
			options.env[pair.slice(0, at)] = pair.slice(at + 1);
			break;
		}
		case '--cols':
			options.cols = number();
			break;
		case '--rows':
			options.rows = number();
			break;
		case '--help':
		case '-h':
			process.stdout.write(USAGE);
			process.exit(0);
			break;
		default:
			if (a.startsWith('-')) {
				fail(`unknown option ${a}`);
			}
			if (options.wasm !== null) {
				fail('one program at a time');
			}
			options.wasm = a;
		}
	}
	if (options.wasm === null) {
		fail('no program named');
	}
	if (options.output === null) {
		options.output = options.wasm.replace(/\.wasm$/, '') + '.html';
	}
	//}}}
	try {
		const page = await pack(options);

		try {
			fs.writeFileSync(options.output, page);
		} catch (e) {
			throw new PackError(`${options.output}: ${e.message}`);
		}
	} catch (e) {
		if (!(e instanceof PackError)) {
			throw e;
		}
		process.stderr.write(`razor-pack: ${e.message}\n`);
		process.exit(1);
	}
}

main(process.argv.slice(2));
//}}}
