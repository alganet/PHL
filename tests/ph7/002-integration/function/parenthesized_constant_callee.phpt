--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised constant or string as a callee, or as new's class before its arguments, is the value it holds
--FILE--
<?php
namespace N;
const K = "strtoupper";
const L = 'N\g';
function g($x) { return "g:$x"; }
function strrev($x) { return "mine"; }
echo (K)("x"), "\n";
echo (L)("y"), "\n";
echo (\N\K)("z"), "\n";
echo ('strrev')("abc"), "\n";
echo strrev("abc"), "\n";
echo ("N\\g")("q"), "\n";
echo (PHP_INT_SIZE > 0 ? 'N\g' : 'x')("t"), "\n";
try { (NOPE)(); } catch (\Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { (1)(); } catch (\Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
class A { function __construct(...$a) { echo static::class, "(", implode(",", $a), ")\n"; } }
const KA = 'N\A';
new (KA)(5);
new (\N\KA)(6, 7);
new ('N\A')(8);
new (A::class)(9);
try { new (NOPE)(1); } catch (\Error $e) { echo $e->getMessage(), "\n"; }
try { new ('A')(1); } catch (\Error $e) { echo $e->getMessage(), "\n"; }
new A(10);
new \N\A(11);
?>
--EXPECT--
X
g:y
Z
cba
mine
g:q
g:t
Error: Undefined constant "N\NOPE"
Error: Value of type int is not callable
N\A(5)
N\A(6,7)
N\A(8)
N\A(9)
Undefined constant "N\NOPE"
Class "A" not found
N\A(10)
N\A(11)
