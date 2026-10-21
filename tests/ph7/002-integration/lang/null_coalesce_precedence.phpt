--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The null coalescing operator's precedence and associativity
--INI--
error_reporting=-1
--FILE--
<?php
// `??` is right-associative and binds looser than `||` and `&&` (tighter than
// `?:` and `or`): `$a ?? $b ?? $c` reads its middle operand in the inner `??`'s
// isset-context, and `$a ?? $b || $c` is `$a ?? ($b || $c)`.
class A {}
$o = new A; $x = null; $z = 0; $f = false; $t = true; $e = '';
var_dump($x ?? $o->field ?? 'd1');
var_dump($o->field ?? $o->other ?? 'd2');
var_dump($x ?? $o->a->b ?? 'd3');
var_dump($z ?? $f || $t);
var_dump($e ?? $t && $f);
var_dump($z ?? $f or $t);
var_dump($z ?? $z ?: 5);
var_dump($t ? $x ?? 1 : 2);
function t($v) { echo "t(", var_export($v, true), ") "; return $v; }
var_dump(t(null) ?? t(null) ?? t(3));
var_dump(($x ?? $o->field) ?? 'd4');
--EXPECTF--
string(2) "d1"
string(2) "d2"
string(2) "d3"
int(0)
string(0) ""
bool(true)
int(5)
int(1)
t(NULL) t(NULL) t(3) int(3)
PHP Warning:  Undefined property: A::$field in %s on line 17
string(2) "d4"
