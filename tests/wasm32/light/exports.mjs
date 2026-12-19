// exports.mjs FILE.wasm
//
// Prints what a WebAssembly module exports and imports, as JSON:
// { "exports": [[name, kind], ...], "imports": [[module, name, kind], ...] }
import fs from 'node:fs';

const module = new WebAssembly.Module(fs.readFileSync(process.argv[2]));

console.log(JSON.stringify({
	exports: WebAssembly.Module.exports(module).map((e) => [e.name, e.kind]),
	imports: WebAssembly.Module.imports(module).map((i) => [i.module, i.name, i.kind])
}));
