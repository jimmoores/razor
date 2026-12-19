#!/usr/bin/env node
/*
 *	razor-serve.mjs -- serve the development page of the Razor WebAssembly
 *	host on this machine
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node razor-serve.mjs [--port N] [--host ADDRESS] [--plugin FILE]...
 *	           [DIRECTORY | PROG.wasm]
 *
 *	razor.html loads the host's files and the program one by one, which a
 *	browser only does for a page that comes over http.  This serves
 *
 *	    /razor/...     the host's files (the directory of this program)
 *	    /...           DIRECTORY (default: the current one; with PROG.wasm,
 *	                   the directory it is in)
 *
 *	to this machine only, and prints the address to open.  It is a tool
 *	for developing, not a web server: for anything else, pack the program
 *	into one page with razor-pack.mjs.
 *
 *	The page runs what is served here, and nothing from elsewhere; a
 *	program and its plug-ins can read whatever is served, so serve only
 *	what they may see.  No page may show these in a frame.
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
import http from 'node:http';
import path from 'node:path';
import { HOST_DIR, pluginFiles } from './razor-nodelib.mjs';

//{{{  constants
const USAGE = `usage: razor-serve.mjs [--port N] [--host ADDRESS] [--plugin FILE]... [DIRECTORY | PROG.wasm]

  --port N         the port to listen on (default 8080; 0: any free one)
  --host ADDRESS   the address to listen on (default 127.0.0.1: this machine only)
  --plugin FILE    a plug-in for the programs, besides those in RAZOR_WASM_PLUGINS
                   and razor-plugin-*.js next to this program
`;

const STATUS_USAGE = 64;

/* the names and addresses under which a machine reaches itself, with a port */
const LOOPBACK = /^(localhost|127(\.\d{1,3}){3}|\[::1\])(:\d+)?$/i;

/*
 * sent with every response: nothing is kept, nothing is taken for another
 * type than the one it is sent as, and no page shows one of these in a
 * frame (a page elsewhere could otherwise lay its own content over a
 * program, and make its user type into it or click it unawares)
 */
const HEADERS = {
	'Cache-Control': 'no-store',
	'X-Content-Type-Options': 'nosniff',
	'X-Frame-Options': 'DENY',
	'Content-Security-Policy': "frame-ancestors 'none'"
};

const TYPES = {
	'.html': 'text/html; charset=utf-8',
	'.js': 'text/javascript; charset=utf-8',
	'.mjs': 'text/javascript; charset=utf-8',
	'.json': 'application/json',
	'.wasm': 'application/wasm',
	'.css': 'text/css; charset=utf-8',
	'.txt': 'text/plain; charset=utf-8',
	'.svg': 'image/svg+xml',
	'.png': 'image/png',
	'.jpg': 'image/jpeg',
	'.gif': 'image/gif'
};
//}}}
//{{{  function makeServer(options)
/*
 *	The server for the directory options.root with the plug-in files
 *	options.plugins ([{ name, file }...]); options.log is called with a
 *	line for each request.  options.local: it is to serve this machine
 *	only.
 */
function makeServer(options) {
	const root = fs.realpathSync(options.root);
	/* plug-ins as the page is told of them: those next to the host by name, the others under a number */
	const plugins = options.plugins.map((p, i) => (path.dirname(p.file) === fs.realpathSync(HOST_DIR) ? { url: path.basename(p.file), file: p.file } : { url: `plugin/${i}/${path.basename(p.file)}`, file: p.file }));

	const send = (request, response, status, type, body) => {
		response.writeHead(status, { 'Content-Type': type, 'Content-Length': Buffer.byteLength(body), ...HEADERS });
		response.end(request.method === 'HEAD' ? undefined : body);
		options.log(`${request.method} ${request.url} ${status}`);
	};
	const sendFile = (request, response, file) => {
		let stat;

		try {
			stat = fs.statSync(file);
		} catch (e) {
			stat = null;
		}
		if (stat === null || !stat.isFile()) {
			send(request, response, 404, 'text/plain; charset=utf-8', 'not found\n');
			return;
		}
		response.writeHead(200, { 'Content-Type': TYPES[path.extname(file).toLowerCase()] || 'application/octet-stream', 'Content-Length': stat.size, ...HEADERS });
		options.log(`${request.method} ${request.url} 200`);
		if (request.method === 'HEAD') {
			response.end();
		} else {
			fs.createReadStream(file).on('error', () => response.destroy()).pipe(response);
		}
	};
	/* the programs of the directory, each with a link to its page */
	const index = () => {
		const programs = fs.readdirSync(root).filter((f) => f.endsWith('.wasm')).sort();
		const items = programs.map((f) => `<li><a href="/razor/razor.html?wasm=/${encodeURIComponent(f)}">${f.replace(/&/g, '&amp;').replace(/</g, '&lt;')}</a></li>`);

		return `<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><title>Razor programs</title></head>\n<body><h1>Razor programs</h1>\n${items.length > 0 ? '<ul>\n' + items.join('\n') + '\n</ul>' : '<p>There is no .wasm file in this directory.</p>'}\n</body></html>\n`;
	};

	return http.createServer((request, response) => {
		let name;

		if (options.local && !LOOPBACK.test(request.headers.host || '')) {
			/* a page from elsewhere whose name was made to point at this machine, to read what is served here */
			send(request, response, 403, 'text/plain; charset=utf-8', 'this server is for this machine only\n');
			return;
		}
		if (request.method !== 'GET' && request.method !== 'HEAD') {
			send(request, response, 405, 'text/plain; charset=utf-8', 'only GET and HEAD\n');
			return;
		}
		try {
			name = decodeURIComponent(new URL(request.url, 'http://localhost').pathname);
		} catch (e) {
			name = '\0';
		}
		if (name.includes('\0')) {
			send(request, response, 400, 'text/plain; charset=utf-8', 'bad request\n');
		} else if (name === '/') {
			send(request, response, 200, 'text/html; charset=utf-8', index());
		} else if (name === '/razor/razor-plugins.json') {
			send(request, response, 200, 'application/json', JSON.stringify(plugins.map((p) => p.url)) + '\n');
		} else if (name.startsWith('/razor/')) {
			const rest = name.slice(7), plugin = plugins.find((p) => p.url === rest);

			/* only the files of the host's directory itself, and the plug-ins that were named */
			if (plugin) {
				sendFile(request, response, plugin.file);
			} else if (rest === '' || rest.includes('/') || rest.includes('\\') || rest.startsWith('.')) {
				send(request, response, 404, 'text/plain; charset=utf-8', 'not found\n');
			} else {
				sendFile(request, response, path.join(HOST_DIR, rest));
			}
		} else {
			/*
			 *	a file below the directory: nothing above it, and nothing
			 *	that is hidden in it (.git, .env); that holds for the name
			 *	that was asked for and for the file a link leads to
			 */
			const below = (file) => (file === root || file.startsWith(root + path.sep)) && !path.relative(root, file).split(path.sep).some((part) => part.startsWith('.'));
			let file = path.resolve(root, '.' + name);

			if (below(file) && !name.split('/').some((part) => part.startsWith('.'))) {
				try {
					file = fs.realpathSync(file);
				} catch (e) {
					file = null;
				}
			} else {
				file = null;
			}
			if (file === null || !below(file)) {
				send(request, response, 404, 'text/plain; charset=utf-8', 'not found\n');
			} else {
				sendFile(request, response, file);
			}
		}
	});
}
//}}}
//{{{  main
function main(argv) {
	const named = [];
	let port = 8080, host = '127.0.0.1', target = null, root, program = null, plugins;
	const fail = (text) => {
		process.stderr.write(`razor-serve: ${text}\n${USAGE}`);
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

		if (eq > 0) {
			value = a.slice(eq + 1);
			a = a.slice(0, eq);
		}
		if (a === '--port') {
			port = Number(need());
			if (!Number.isInteger(port) || port < 0 || port > 65535) {
				fail(`--port ${value}: not a port`);
			}
		} else if (a === '--host') {
			host = need();
		} else if (a === '--plugin') {
			named.push(need());
		} else if (a === '--help' || a === '-h') {
			process.stdout.write(USAGE);
			process.exit(0);
		} else if (a.startsWith('-')) {
			fail(`unknown option ${a}`);
		} else if (target !== null) {
			fail('one directory or program at a time');
		} else {
			target = a;
		}
	}
	//}}}
	try {
		root = target === null ? process.cwd() : target;
		if (!fs.statSync(root).isDirectory()) {
			program = path.basename(root);
			root = path.dirname(path.resolve(root));
		}
		plugins = pluginFiles(named);
	} catch (e) {
		process.stderr.write(`razor-serve: ${e.code === 'ENOENT' ? target + ': no such file or directory' : e.message}\n`);
		process.exit(1);
	}

	const server = makeServer({ root, plugins, local: LOOPBACK.test(host.includes(':') ? `[${host}]` : host), log: (line) => process.stdout.write(line + '\n') });

	server.on('error', (e) => {
		process.stderr.write(`razor-serve: ${e.code === 'EADDRINUSE' ? `port ${port} is in use (say --port N; 0 picks a free one)` : e.message}\n`);
		process.exit(1);
	});
	server.listen(port, host, () => {
		const address = server.address();
		const origin = `http://${address.family === 'IPv6' ? '[' + address.address + ']' : address.address}:${address.port}`;

		process.stdout.write(`razor-serve: serving ${root}\n`);
		process.stdout.write(`razor-serve: open ${origin}/${program === null ? '' : 'razor/razor.html?wasm=/' + encodeURIComponent(program)}\n`);
	});
	for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) {
		process.on(signal, () => process.exit(0));
	}
}

main(process.argv.slice(2));
//}}}
