--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Closures from the same callable compare equal; real closures only to themselves
--FILE--
<?php
function f() {}
$mk = fn() => function () {};
$a = $mk(); $b = $mk();
var_dump($a == $b, $a == $a, $a != $b);
var_dump(f(...) == f(...), strlen(...) == strlen(...), f(...) == Closure::fromCallable('f'));
var_dump(f(...) == $a, f(...) == "f", f(...) == true, f(...) == null);
var_dump(in_array(f(...), [strlen(...), f(...)]), in_array($a, [$b]));
class C { function m() {} static function s() {} }
$o = new C;
var_dump($o->m(...) == $o->m(...), $o->m(...) == (new C)->m(...), C::s(...) == C::s(...), $o->m(...) == $o);
var_dump(f(...) < f(...), f(...) <=> f(...), $a <=> $b);
--EXPECT--
bool(false)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(false)
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(false)
int(0)
int(1)
