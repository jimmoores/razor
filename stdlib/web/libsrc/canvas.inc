--
--	canvas.inc -- types and constants of the canvas module
--	Copyright (C) 2026 The Razor developers
--
--	This library is free software; you can redistribute it and/or
--	modify it under the terms of the GNU Lesser General Public
--	License as published by the Free Software Foundation, either
--	version 2 of the License, or (at your option) any later version.
--
--	This library is distributed in the hope that it will be useful,
--	but WITHOUT ANY WARRANTY; without even the implied warranty of
--	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
--	Lesser General Public License for more details.
--
--	You should have received a copy of the GNU Lesser General Public
--	License along with this library.  If not, see
--	<http://www.gnu.org/licenses/>.
--

--** @module canvas

--{{{  constants
--* The longest text, in bytes, that a [@ref CANVAS.COMMAND] can carry.
VAL INT CANVAS.MAX.TEXT IS 256:
--}}}
--{{{  PROTOCOL CANVAS.COMMAND
--* What [@ref canvas.server] can be asked to draw.
-- Coordinates and colours are as for the operations of the canvas
-- ([@ref canvas.fill.rect] for [@code draw.fill.rect] and so on; a line is
-- [@ref canvas.line]).  No command has the name of an operation of the
-- raster libraries, which programs use next to a display: their
-- [@code draw.line] and [@code draw.text] draw into a raster.
PROTOCOL CANVAS.COMMAND
  CASE
    --* Set the colour for areas and text: colour.
    draw.fill.colour; INT
    --* Set the colour for lines and outlines: colour.
    draw.stroke.colour; INT
    --* Set the width of lines: width.
    draw.line.width; REAL32
    --* Set the font for text: a CSS font description.
    draw.font; INT::[]BYTE
    --* Make the whole canvas transparent.
    draw.clear
    --* Fill a rectangle: x; y; width; height.
    draw.fill.rect; INT; INT; INT; INT
    --* Outline a rectangle: x; y; width; height.
    draw.stroke.rect; INT; INT; INT; INT
    --* Draw a line: x0; y0; x1; y1.
    draw.stroke.line; INT; INT; INT; INT
    --* Fill a circle: x; y; radius.
    draw.fill.circle; INT; INT; INT
    --* Outline a circle: x; y; radius.
    draw.stroke.circle; INT; INT; INT
    --* Draw text: x; y; the text.
    draw.fill.text; INT; INT; INT::[]BYTE
    --* End the server.
    draw.quit
:
--}}}
