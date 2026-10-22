--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
declare(ticks=N): a value given as a string, a float or a hex literal, 0 for none; set inside a function body it holds for the rest of the file; and exit() inside a tick callback ends the script
--FILE--
<?php
register_tick_function(function () { echo "  t\n"; });
function inside() { declare(ticks=1); echo "in fn\n"; }
echo "before fn call (not ticked yet)\n";
inside();
echo "after fn: the file-level setting persists\n";
declare(ticks=0);
echo "zero\n";
declare(ticks='2');
echo "s1\n"; echo "s2\n"; echo "s3\n"; echo "s4\n";
declare(ticks=1.9);
echo "f1\n"; echo "f2\n";
declare(ticks=0x2);
echo "h1\n"; echo "h2\n";
register_tick_function(function () { exit("    bye\n"); });
echo "last\n";
echo "never\n";
--EXPECT--
before fn call (not ticked yet)
  t
  t
in fn
  t
  t
after fn: the file-level setting persists
  t
zero
s1
  t
s2
s3
  t
s4
f1
  t
f2
  t
h1
h2
  t
last
  t
    bye
