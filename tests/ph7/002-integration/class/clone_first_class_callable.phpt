--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone(...) makes a first-class callable of the clone() function
--FILE--
<?php
$x = new stdClass;
var_dump(\clone($x));
var_dump(array_map('clone', [$x]));
var_dump(is_callable('clone'), function_exists('clone'));
$f = clone(...);
var_dump($f($x));
$g = \clone(...);
var_dump($g($x) !== $x);
var_dump(clone ( ... ) instanceof Closure);
class Priv { private function __clone() {} public function viaMap() { return array_map(clone(...), [$this]); } }
$p = new Priv;
var_dump($p->viaMap()[0] !== $p);
try { array_map(clone(...), [$p]); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

--EXPECT--
object(stdClass)#2 (0) {
}
array(1) {
  [0]=>
  object(stdClass)#2 (0) {
  }
}
bool(true)
bool(true)
object(stdClass)#3 (0) {
}
bool(true)
bool(true)
bool(true)
Error: Call to private method Priv::__clone() from global scope
