--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment target's base that runs is evaluated before the value
--FILE--
<?php
/* php evaluates an assignment target's base where it is written -- a call
 * there, or a static property's computed class -- ahead of the value; a plain
 * variable it reads at the write */
class A { public static $h = 0; public static $a = []; public $p; public $q = []; }
$o = new A;
function o() { global $o; echo "obj "; return $o; }
function c() { echo "class "; return 'A'; }
function v() { echo "value "; return 7; }
function k() { echo "key "; return 0; }
o()->p = v(); echo "\n";
o()->q[k()] = v(); echo "\n";
o()->p .= v(); echo "\n";
c()::$h = v(); echo "\n";
c()::$a[k()] = v(); echo "\n";
c()::$h += v(); echo "\n";
$x = o()->p = o()->q = v(); echo "\n";
echo json_encode([$o->p, $o->q, A::$h, A::$a]), "\n";
--EXPECT--
obj value 
obj key value 
obj value 
class value 
class key value 
class value 
obj obj value 
[7,7,14,[7]]
