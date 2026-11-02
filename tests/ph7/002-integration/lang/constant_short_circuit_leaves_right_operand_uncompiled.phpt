--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant left operand that decides && or || leaves the right operand uncompiled
--FILE--
<?php
// Compile errors in a right operand that is never compiled do not exist.
var_dump(false && new class { public $p { get; set; } });
var_dump(true || f(a: 1, 2));
var_dump(0 and new class { abstract function f(); });
var_dump('x' or $this);

// The answer is the bool, and nothing on the right runs.
$n = 0;
var_dump(false && $n++, null || $n++ > 5, $n);
var_dump(true && 1, false || '', 1 && 0);

// A dead yield still makes a generator.
function g() { var_dump(false && yield 1); }
echo get_class(g()), "\n";
?>
--EXPECT--
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(false)
int(1)
bool(true)
bool(false)
bool(false)
Generator
