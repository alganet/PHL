--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
declare(ticks=N) followed by one statement and no braces ticks that statement alone, as its braced form does, and leaves a later declare(strict_types) free to follow
--FILE--
<?php
register_tick_function(function () { echo "  t\n"; });
echo "a\n";
declare(ticks=1) echo "b\n";
echo "c: not ticked\n";
declare(ticks=1) if (1) { echo "d\n"; echo "e\n"; }
echo "f\n";
declare(ticks=1) for ($i = 0; $i < 2; $i++) echo "g$i\n";
echo "h\n";
declare(ticks=1) while (0);
echo "i\n";
declare(ticks=1) declare(ticks=2) echo "j\n";
echo "k\n";
function g() { declare(ticks=1) echo "in g\n"; echo "g: not ticked\n"; }
g();
declare(ticks=1) try { echo "try\n"; } finally { echo "finally\n"; }
echo "l\n";
declare(ticks=1); declare(ticks=2) echo "m\n";
echo "n: the file's setting again\n";
--EXPECT--
a
b
  t
c: not ticked
d
  t
e
  t
f
g0
  t
g1
  t
  t
h
  t
i
j
k
in g
  t
g: not ticked
try
  t
finally
  t
  t
l
  t
m
n: the file's setting again
  t
