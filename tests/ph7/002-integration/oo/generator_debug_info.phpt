--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Generator shows the function it runs, through php 8.5's __debugInfo()
--DESCRIPTION--
php 8.5 gives Generator a `__debugInfo()` that answers `['function' => NAME]`
-- `K::m` for a method, a closure's `{closure:...}` -- which is what
var_dump() and print_r() show of one; the (array) cast, json_encode() and
get_object_vars() still see nothing. Generator's methods list in php's
declaration order. Here a generator dumped as an empty object, the method
did not exist, and the methods listed in another order.
--FILE--
<?php
function gen() { yield 1; }
class K { function m() { yield 1; } static function s() { yield 2; } }
$g = gen();
var_dump($g, $g->__debugInfo());
print_r($g); echo "\n";
var_dump((new K)->m(), K::s());
var_dump(str_replace(__FILE__, 'F', (function () { yield 1; })()->__debugInfo()['function']));
$done = gen(); foreach ($done as $v) {} var_dump($done);
var_dump((array) $g, json_encode($g), get_object_vars($g));
echo implode(' ', array_filter(array_map(fn($m) => $m->name, (new ReflectionClass('Generator'))->getMethods()), fn($n) => $n !== '__destruct')), "\n";
--EXPECT--
object(Generator)#1 (1) {
  ["function"]=>
  string(3) "gen"
}
array(1) {
  ["function"]=>
  string(3) "gen"
}
Generator Object
(
    [function] => gen
)

object(Generator)#3 (1) {
  ["function"]=>
  string(4) "K::m"
}
object(Generator)#4 (1) {
  ["function"]=>
  string(4) "K::s"
}
string(13) "{closure:F:8}"
object(Generator)#3 (1) {
  ["function"]=>
  string(3) "gen"
}
array(0) {
}
string(2) "{}"
array(0) {
}
rewind valid current key next send throw getReturn __debugInfo
