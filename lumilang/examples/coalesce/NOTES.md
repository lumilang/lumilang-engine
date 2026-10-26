# coalesce

`||` and `&&` in an expression: a value or its fallback, and an or / and of two flags.

## What this demonstrates

- **A value or its fallback.** The fill's width is `(level || 50) * 1%`: `level` is declared 0 until the server
  has a reading, and 0 is false, so the bar shows half until one arrives. Set `level` and the bar follows it.
- **Or and and between flags.** A comparison or a 0/1 key is 1 or 0, so `door || window` lights the first pill
  when either is open and `door && window` the second when both are. They pick a class (`lit` or `dim`) exactly
  as `door + window > 0` and `door * window` would, in one operator each.
- **It is the deciding operand, not a 1.** `a || b` is `a` unless `a` is 0, and then `b`; `a && b` is `a` when
  `a` is 0, and otherwise `b`. `a || b || c` is the first of the three that is not 0.
- **A real 0 takes the fallback.** A level of exactly 0 cannot be told from no reading; where 0 is a real value,
  send a second key saying a reading exists and pick on that. A key the document never declares is not a
  fallback case: the whole value takes its `min`.
- **Numbers only.** A label's words come from a text pick (`{"expr": "level", "then": "Level", "else":
  "Level (default)"}`), never from an expression.

## What it costs

Measured on the host renderer at 320x240: 3,224 B of the LVGL pool at build and 8 nodes. Each `||` or `&&` is one
instruction in the compiled expression, the same as a `+`.

## Look at

With no reading, the title says "Level (default)", the bar is half full and only "Door or window open" is lit.
With `level` 80 and both open, the bar is four fifths full and both pills are lit.
