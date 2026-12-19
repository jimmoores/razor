/*
 *	test-term.mjs -- unit tests of the terminal (razor-term.js): the
 *	screen model and the translation of keys, which need no browser
 *	Copyright (C) 2026 The Razor developers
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
import RazorTerminal from '../razor-term.js';

const { Screen, keyBytes, pasteBytes } = RazorTerminal;
const ESC = '\x1b';

/* a screen that has received TEXT */
function screen(text, cols = 80, rows = 25) {
	const s = new Screen(cols, rows);

	s.write(text);
	return s;
}

export default function register(test) {
	//{{{  control characters
	test('a new screen is 80 x 25, blank, with the cursor at the top left', () => {
		const s = new Screen();

		assert.equal(s.cols, 80);
		assert.equal(s.rows, 25);
		assert.equal(s.text(), '');
		assert.deepEqual([s.x, s.y], [0, 0]);
		assert.equal(s.cursorVisible, true);
	});
	test('LF goes to the next line and to column 0', () => {
		const s = screen('ab\ncd');

		assert.equal(s.text(), 'ab\ncd');
		assert.deepEqual([s.x, s.y], [2, 1]);
	});
	test('CR LF is one line break, like LF alone', () => {
		assert.equal(screen('ab\r\ncd\r\n').text(), 'ab\ncd');
		assert.equal(screen('ab\n\ncd').text(), 'ab\n\ncd');
	});
	test('CR returns to column 0 without a new line', () => {
		const s = screen('abc\rX');

		assert.equal(s.text(), 'Xbc');
		assert.deepEqual([s.x, s.y], [1, 0]);
	});
	test('BS moves left, stops at column 0, erases nothing', () => {
		assert.equal(screen('abc\b\bX').text(), 'aXc');
		assert.equal(screen('\b\bab').text(), 'ab');
		assert.equal(screen('ab\b \b').text(), 'a');
	});
	test('TAB goes to the next multiple of 8 and stops in the last column', () => {
		const s = screen('a\tb\t\tc');

		assert.equal(s.lineText(0), 'a' + ' '.repeat(7) + 'b' + ' '.repeat(15) + 'c');
		s.write('\r' + '\t'.repeat(20));
		assert.equal(s.x, 79);
	});
	test('BEL rings and changes nothing on the screen', () => {
		const s = screen('a\x07b');

		assert.equal(s.text(), 'ab');
		assert.equal(s.takeChanges().bells, 1);
		assert.equal(s.takeChanges().bells, 0);
	});
	//}}}
	//{{{  cursor movement
	test('CSI H and f place the cursor (row ; column, from 1), defaults and limits', () => {
		const s = screen(`${ESC}[3;5HX${ESC}[2;1fY${ESC}[HZ`);

		assert.equal(s.lineText(2), '    X');
		assert.equal(s.lineText(1), 'Y');
		assert.equal(s.lineText(0), 'Z');
		s.write(`${ESC}[99;999H`);
		assert.deepEqual([s.x, s.y], [79, 24]);
		s.write(`${ESC}[0;0H`);
		assert.deepEqual([s.x, s.y], [0, 0]);
		s.write(`${ESC}[5H`);
		assert.deepEqual([s.x, s.y], [0, 4]);
		s.write(`${ESC}[;7H`);
		assert.deepEqual([s.x, s.y], [6, 0]);
	});
	test('CSI A B C D move by a count (default 1) and stop at the edges', () => {
		const s = screen(`${ESC}[10;10H`);

		s.write(`${ESC}[A`);
		assert.deepEqual([s.x, s.y], [9, 8]);
		s.write(`${ESC}[3B`);
		assert.deepEqual([s.x, s.y], [9, 11]);
		s.write(`${ESC}[5C`);
		assert.deepEqual([s.x, s.y], [14, 11]);
		s.write(`${ESC}[2D`);
		assert.deepEqual([s.x, s.y], [12, 11]);
		s.write(`${ESC}[0D`);
		assert.deepEqual([s.x, s.y], [11, 11]);
		s.write(`${ESC}[99A${ESC}[99D`);
		assert.deepEqual([s.x, s.y], [0, 0]);
		s.write(`${ESC}[99B${ESC}[999C`);
		assert.deepEqual([s.x, s.y], [79, 24]);
		assert.equal(s.scrollback.length, 0);
	});
	//}}}
	//{{{  erasing
	test('CSI K erases in the line: 0 to the end, 1 to the start, 2 all', () => {
		const line = 'abcdefghij';
		let s = screen(`${line}${ESC}[1;5H${ESC}[K`);

		assert.equal(s.lineText(0), 'abcd');
		s = screen(`${line}${ESC}[1;5H${ESC}[0K`);
		assert.equal(s.lineText(0), 'abcd');
		s = screen(`${line}${ESC}[1;5H${ESC}[1K`);
		assert.equal(s.lineText(0), '     fghij');
		s = screen(`${line}\nnext${ESC}[1;5H${ESC}[2K`);
		assert.equal(s.text(), '\nnext');
		assert.deepEqual([s.x, s.y], [4, 0]);
	});
	test('CSI J erases in the screen: 0 below, 1 above, 2 all, cursor unmoved', () => {
		const fill = 'one\ntwo\nthree\nfour';
		let s = screen(`${fill}${ESC}[2;2H${ESC}[J`);

		assert.equal(s.text(), 'one\nt');
		s = screen(`${fill}${ESC}[2;2H${ESC}[0J`);
		assert.equal(s.text(), 'one\nt');
		s = screen(`${fill}${ESC}[2;2H${ESC}[1J`);
		assert.equal(s.text(), '\n  o\nthree\nfour');
		s = screen(`${fill}${ESC}[2;2H${ESC}[2J`);
		assert.equal(s.text(), '');
		assert.deepEqual([s.x, s.y], [1, 1]);
	});
	test('erased cells take the background colour in force', () => {
		const s = screen(`abc${ESC}[44m${ESC}[1;2H${ESC}[K`);

		assert.equal(s.cell(0, 0).bg, null);
		assert.equal(s.cell(1, 0).bg, 4);
		assert.equal(s.cell(79, 0).bg, 4);
		assert.equal(s.cell(1, 0).ch, ' ');
	});
	//}}}
	//{{{  cursor visibility, colours
	test('CSI ?25l hides the cursor and ?25h shows it', () => {
		const s = screen(`${ESC}[?25l`);

		assert.equal(s.cursorVisible, false);
		s.write(`${ESC}[?25h`);
		assert.equal(s.cursorVisible, true);
	});
	test('SGR 0 1 2 5 7, colours 30-37 and 40-47, lists with ;', () => {
		const s = screen(`${ESC}[1mb${ESC}[0;2md${ESC}[0;5mk${ESC}[0;7mi${ESC}[0;31;42mc${ESC}[1;33;44mm${ESC}[mn`);
		const plain = { fg: null, bg: null, bold: false, dim: false, blink: false, inverse: false, underline: false };

		assert.deepEqual(s.cell(0, 0), { ...plain, ch: 'b', bold: true });
		assert.deepEqual(s.cell(1, 0), { ...plain, ch: 'd', dim: true });
		assert.deepEqual(s.cell(2, 0), { ...plain, ch: 'k', blink: true });
		assert.deepEqual(s.cell(3, 0), { ...plain, ch: 'i', inverse: true });
		assert.deepEqual(s.cell(4, 0), { ...plain, ch: 'c', fg: 1, bg: 2 });
		assert.deepEqual(s.cell(5, 0), { ...plain, ch: 'm', fg: 3, bg: 4, bold: true });
		assert.deepEqual(s.cell(6, 0), { ...plain, ch: 'n' });
		for (let c = 0; c < 8; c++) {
			const t = screen(`${ESC}[${30 + c}mx${ESC}[${40 + c}my`);

			assert.equal(t.cell(0, 0).fg, c);
			assert.equal(t.cell(1, 0).bg, c);
		}
	});
	test('bright colours 90-97 and 100-107, default colours 39 and 49', () => {
		const s = screen(`${ESC}[94;103mx${ESC}[39my${ESC}[49mz`);

		assert.deepEqual([s.cell(0, 0).fg, s.cell(0, 0).bg], [12, 11]);
		assert.deepEqual([s.cell(1, 0).fg, s.cell(1, 0).bg], [null, 11]);
		assert.deepEqual([s.cell(2, 0).fg, s.cell(2, 0).bg], [null, null]);
	});
	//}}}
	//{{{  lines: wrapping, scrolling, size
	test('text wraps after the last column, and a full line followed by LF breaks once', () => {
		let s = screen('x'.repeat(81));

		assert.equal(s.lineText(0), 'x'.repeat(80));
		assert.equal(s.lineText(1), 'x');
		s = screen('x'.repeat(80) + '\ny');
		assert.equal(s.lineText(1), 'y');
		assert.equal(s.lineText(2), '');
		s = screen('x'.repeat(80) + '\r\ny');
		assert.equal(s.lineText(1), 'y');
	});
	test('the screen scrolls at the bottom and keeps what scrolled off', () => {
		const s = new Screen(80, 25);

		for (let i = 1; i <= 30; i++) {
			s.write(`line ${i}\n`);
		}
		assert.equal(s.lineText(0), 'line 7');
		assert.equal(s.lineText(23), 'line 30');
		assert.equal(s.y, 24);
		assert.equal(s.scrollback.length, 6);
		assert.equal(s.allText().split('\n')[0], 'line 1');
		assert.equal(s.allText().split('\n').length, 30);
	});
	test('the lines that scrolled off are kept up to a limit', () => {
		const s = new Screen(20, 5, { scrollback: 50 });
		let changes;

		for (let i = 1; i <= 200; i++) {
			s.write(`${i}\n`);
		}
		assert.equal(s.scrollback.length, 50);
		assert.equal(s.allText().split('\n')[0], '147');
		changes = s.takeChanges();
		assert.equal(changes.pushed.length, 50);
		s.write('x\ny\n');
		changes = s.takeChanges();
		assert.equal(changes.pushed.length, 2);
		assert.equal(changes.dropped, 2);
	});
	test('resize keeps the text and the cursor in view', () => {
		const s = new Screen(80, 25);

		for (let i = 1; i <= 25; i++) {
			s.write(`row ${i}` + (i < 25 ? '\n' : ''));
		}
		s.resize(40, 10);
		assert.deepEqual([s.cols, s.rows], [40, 10]);
		assert.equal(s.lineText(9), 'row 25');
		assert.equal(s.lineText(0), 'row 16');
		assert.equal(s.y, 9);
		assert.equal(s.allText().split('\n')[0], 'row 1');
		s.resize(100, 30);
		assert.deepEqual([s.cols, s.rows], [100, 30]);
		assert.equal(s.lineText(9), 'row 25');
		s.write(`${ESC}[30;100HZ`);
		assert.equal(s.lineText(29).length, 100);
	});
	test('a new screen takes its size as resize does: whole numbers, at least 2 columns and 1 row', () => {
		for (const [cols, rows, size] of [[-1, 25, [2, 25]], [1.5, 25, [2, 25]], [80, -3, [80, 1]], [10.7, 3.2, [10, 3]], [0, 0, [2, 1]], [40, 10, [40, 10]]]) {
			const s = new Screen(cols, rows);

			assert.deepEqual([s.cols, s.rows, s.lines.length, s.lines[0].text.length], [...size, size[1], size[0]], `${cols} x ${rows}`);
			s.write('ab\ncd');
			assert.equal(s.allText(), 'ab\ncd');
			s.resize(cols, rows);
			assert.deepEqual([s.cols, s.rows], size, `resize to ${cols} x ${rows}`);
		}
	});
	//}}}
	//{{{  pieces
	test('UTF-8 that arrives in pieces is one character', () => {
		const s = new Screen();
		const bytes = new TextEncoder().encode('h\u00e9\u20ac!');

		for (const b of bytes) {
			s.write(Uint8Array.of(b));
		}
		assert.equal(s.text(), 'h\u00e9\u20ac!');
		assert.equal(s.x, 4);
	});
	test('a byte that is not UTF-8 shows as the replacement character', () => {
		const s = new Screen();

		s.write(Uint8Array.of(0x61, 0xff, 0x62));
		assert.equal(s.text(), 'a\ufffdb');
	});
	test('an escape sequence that arrives in pieces works', () => {
		const s = new Screen();

		for (const piece of [ESC, '[', '3', '1', 'm', 'r', ESC, '[2', ';3', 'H', 'x']) {
			s.write(piece);
		}
		assert.equal(s.cell(0, 0).fg, 1);
		assert.equal(s.lineText(1), '  x');
	});
	test('sequences the terminal does not know are swallowed whole', () => {
		const s = screen(`a${ESC}[?1049hb${ESC}]0;a title\x07c${ESC}(Bd${ESC}[38;5;200me${ESC}[4 qf${ESC}]8;;x${ESC}\\g${ESC}[>0ch${ESC}=i`);

		assert.equal(s.text(), 'abcdefghi');
	});
	test('a control character inside an escape sequence still acts', () => {
		const s = screen(`abc${ESC}[\r3Cx`);

		assert.equal(s.text(), 'abcx');
	});
	test('finish gives up what was half received and starts clean', () => {
		const s = new Screen();

		s.write(Uint8Array.of(0x61, 0xc3));
		s.finish();
		assert.equal(s.text(), 'a\ufffd');
		s.write(`${ESC}[3`);
		s.finish();
		s.write('1mz');
		assert.equal(s.text(), 'a\ufffd1mz');
	});
	//}}}
	//{{{  what a display is told
	test('takeChanges names the lines that changed, once', () => {
		const s = new Screen(20, 5);
		let changes;

		s.takeChanges();
		s.write(`${ESC}[3;1Hx`);
		changes = s.takeChanges();
		assert.deepEqual(changes.lines, [0, 2]);
		assert.deepEqual(s.takeChanges().lines, []);
		s.write('\n\n\n\n');
		changes = s.takeChanges();
		assert.equal(changes.pushed.length, 2);
		assert.deepEqual(changes.lines, [0, 1, 2, 3, 4]);
	});
	test('a megabyte of text is handled quickly', () => {
		const s = new Screen();
		const chunk = new TextEncoder().encode(('0123456789'.repeat(6) + '\n').repeat(256));
		const started = Date.now();

		for (let i = 0; i < 64; i++) {
			s.write(chunk);
			s.takeChanges();
		}
		assert.ok(Date.now() - started < 3000, `it took ${Date.now() - started} ms`);
		assert.equal(s.scrollback.length, 1000);
	});
	//}}}
	//{{{  keys
	test('keys: Enter is 10, Backspace 127, Tab 9, Escape 27, and no echo is involved', () => {
		assert.deepEqual(keyBytes({ key: 'Enter' }), [10]);
		assert.deepEqual(keyBytes({ key: 'Backspace' }), [127]);
		assert.deepEqual(keyBytes({ key: 'Tab' }), [9]);
		assert.deepEqual(keyBytes({ key: 'Escape' }), [27]);
		assert.deepEqual(keyBytes({ key: 'a' }), [97]);
		assert.deepEqual(keyBytes({ key: 'A', shiftKey: true }), [65]);
		assert.deepEqual(keyBytes({ key: ' ' }), [32]);
	});
	test('keys: an arrow is ESC [ A-D, three bytes in one piece', () => {
		assert.deepEqual(keyBytes({ key: 'ArrowUp' }), [27, 91, 65]);
		assert.deepEqual(keyBytes({ key: 'ArrowDown' }), [27, 91, 66]);
		assert.deepEqual(keyBytes({ key: 'ArrowRight' }), [27, 91, 67]);
		assert.deepEqual(keyBytes({ key: 'ArrowLeft' }), [27, 91, 68]);
	});
	test('keys: Control with a letter is the control code', () => {
		for (let c = 1; c <= 26; c++) {
			const letter = String.fromCharCode(96 + c);

			if (letter !== 'v') {
				assert.deepEqual(keyBytes({ key: letter, ctrlKey: true }), [c], letter);
				assert.deepEqual(keyBytes({ key: letter.toUpperCase(), ctrlKey: true, shiftKey: true }), [c], letter);
			}
		}
		assert.deepEqual(keyBytes({ key: '[', ctrlKey: true }), [27]);
		assert.deepEqual(keyBytes({ key: '\\', ctrlKey: true }), [28]);
		assert.deepEqual(keyBytes({ key: ' ', ctrlKey: true }), [0]);
		assert.deepEqual(keyBytes({ key: '@', ctrlKey: true }), [0]);
		/* a keyboard without Latin letters (here the Cyrillic letter on the C key): the place of the key decides */
		assert.deepEqual(keyBytes({ key: '\u0441', code: 'KeyC', ctrlKey: true }), [3]);
	});
	test('keys: Control-V is left to the page (paste), except on a Macintosh', () => {
		assert.equal(keyBytes({ key: 'v', ctrlKey: true }), null);
		assert.deepEqual(keyBytes({ key: 'v', ctrlKey: true }, { mac: true }), [22]);
	});
	test('keys: what is not the terminal\'s is left alone', () => {
		assert.equal(keyBytes({ key: 'r', metaKey: true }), null);
		assert.equal(keyBytes({ key: 'F5' }), null);
		assert.equal(keyBytes({ key: 'Shift' }), null);
		assert.equal(keyBytes({ key: 'Dead' }), null);
		assert.equal(keyBytes({ key: 'a', isComposing: true }), null);
		assert.equal(keyBytes({ key: 'Tab', shiftKey: true }), null);
		assert.equal(keyBytes({ key: 'd', altKey: true }), null);
		assert.equal(keyBytes({ key: '1', ctrlKey: true }), null);
	});
	test('keys: characters beyond ASCII are UTF-8, and the byte 255 never occurs', () => {
		assert.deepEqual(keyBytes({ key: '\u00e9' }), [0xc3, 0xa9]);
		assert.deepEqual(keyBytes({ key: '\u00ff' }), [0xc3, 0xbf]);
		assert.deepEqual(keyBytes({ key: '\u20ac' }), [0xe2, 0x82, 0xac]);
		assert.deepEqual(keyBytes({ key: '\u{1f600}' }), [0xf0, 0x9f, 0x98, 0x80]);
		assert.deepEqual(keyBytes({ key: '@', ctrlKey: true, altKey: true }), [64]);
		assert.deepEqual(keyBytes({ key: '\u2202', altKey: true }, { mac: true }), [0xe2, 0x88, 0x82]);
		for (let c = 32; c < 0x3000; c++) {
			const bytes = keyBytes({ key: String.fromCharCode(c) });

			assert.ok(bytes !== null && !bytes.includes(255), `character ${c}`);
		}
	});
	test('paste: the text as UTF-8, every kind of line end as one LF', () => {
		assert.deepEqual(pasteBytes('a\r\nb\rc\nd'), [97, 10, 98, 10, 99, 10, 100]);
		assert.deepEqual(pasteBytes('\u00e9'), [0xc3, 0xa9]);
		assert.deepEqual(pasteBytes(''), []);
	});
	//}}}
}
