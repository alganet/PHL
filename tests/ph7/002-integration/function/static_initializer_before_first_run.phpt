--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static variable shows its compile-time folded initializer, or NULL, before its first run
--FILE--
<?php
const K = 'k';
class C { const X = 'x'; }
$f = function () { static $a = 5; static $b = K; static $c = C::X; static $d = [1, K]; static $e = UNDEF_C; static $g = 1 + 2; static $h = PHP_INT_SIZE; };
var_dump($f);
var_dump((new ReflectionFunction($f))->getStaticVariables());
function g() { static $n = PHP_INT_SIZE * 2; static $u = K; return ++$n; }
var_dump((new ReflectionFunction('g'))->getStaticVariables());
g();
var_dump((new ReflectionFunction('g'))->getStaticVariables());

--EXPECTF--
object(Closure)#1 (4) {
  ["name"]=>
  string(%d) "{closure:%s:4}"
  ["file"]=>
  string(%d) "%s"
  ["line"]=>
  int(4)
  ["static"]=>
  array(7) {
    ["a"]=>
    int(5)
    ["b"]=>
    NULL
    ["c"]=>
    string(1) "x"
    ["d"]=>
    NULL
    ["e"]=>
    NULL
    ["g"]=>
    int(3)
    ["h"]=>
    int(8)
  }
}
array(7) {
  ["a"]=>
  int(5)
  ["b"]=>
  NULL
  ["c"]=>
  string(1) "x"
  ["d"]=>
  NULL
  ["e"]=>
  NULL
  ["g"]=>
  int(3)
  ["h"]=>
  int(8)
}
array(2) {
  ["n"]=>
  int(16)
  ["u"]=>
  NULL
}
array(2) {
  ["n"]=>
  int(17)
  ["u"]=>
  string(1) "k"
}
