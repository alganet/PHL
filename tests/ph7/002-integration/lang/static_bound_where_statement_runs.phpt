--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static variable is bound and initialized where its statement runs
--FILE--
<?php
function g() { echo "g\n"; return 5; }
function f1() { echo "a\n"; static $s = g(); echo "$s\n"; }
f1(); f1();
function f2($x) { if ($x) { static $s = 7; } return $s ?? "unset"; }
var_dump(f2(0), f2(1), f2(0));
function f3() { static $s = throw new Exception("x"); echo "body\n"; }
for ($i = 0; $i < 2; $i++) {
    try { f3(); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
}
function f4() { $s = 5; static $s; var_dump($s); $s = 9; }
f4(); f4();
function f5() { var_dump(isset($s)); static $s = 1; var_dump($s); }
f5();
function f6() { for ($i = 0; $i < 3; $i++) { static $n = 0; $n++; } return $n; }
echo f6(), f6(), "\n";
$f = function () { static $n = 0; return ++$n; };
$f(); echo $f(), "\n";
$c = clone $f; echo $c(), $f(), "\n";
function gen() { static $s = 0; yield ++$s; yield ++$s; }
foreach (gen() as $v) echo $v;
foreach (gen() as $v) echo $v;
echo "\n";
class A { function m() { static $n = 0; return ++$n; } static function k() { static $x = static::class; return $x; } }
class B extends A {}
$a = new A; $b = new B;
echo $a->m(), $a->m(), $b->m(), "\n";
echo A::k(), B::k(), "\n";
function f7() { static $a = 1, $b = 2; return [$a, $b]; }
var_dump(f7());
function f8() {
    try { static $s = throw new Exception("in"); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
    echo "after\n";
}
f8(); f8();
function f9() { static $s = 0; $s++; $fn = function () use (&$s) { $s += 10; }; $fn(); return $s; }
echo f9(), " ", f9(), "\n";
function f10() { echo (new ReflectionFunction("f10"))->getStaticVariables()["s"] ?? "null", "\n"; static $s = 4; }
f10(); f10();
function f11() { $fiber = new Fiber(function () { static $q = 0; Fiber::suspend(++$q); }); return $fiber->start(); }
echo f11(), f11(), "\n";
?>
--EXPECT--
a
g
5
a
5
string(5) "unset"
int(7)
string(5) "unset"
caught x
caught x
NULL
int(9)
bool(false)
int(1)
36
2
33
1234
123
AA
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(2)
}
caught in
after
caught in
after
11 22
4
4
11
