--
--	say.inc -- what the programs of this directory share
--

--* Write a string to a channel of bytes, byte by byte.
PROC say (VAL []BYTE s, CHAN BYTE out!)
  SEQ i = 0 FOR SIZE s
    out ! s[i]
:

--* Wait long enough for the screen and error processes to have written
-- the complete lines that they have been sent.  A program that is
-- stopped by an error loses what they still hold, here as on every
-- other target.
PROC settle ()
  TIMER tim:
  INT t:
  SEQ
    tim ? t
    tim ? AFTER t PLUS 20000
:
