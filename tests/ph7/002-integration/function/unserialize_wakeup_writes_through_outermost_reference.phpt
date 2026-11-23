--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property bound by R: to unserialize()'s result is a reference to it: a __wakeup() writing it replaces the answer
--FILE--
<?php
class W { public $r; function __wakeup() { $this->r = 'changed'; } }
$s = 'O:1:"W":1:{s:1:"r";R:1;}';
var_dump(unserialize($s));
class V { public $a; public $b; function __wakeup() { $this->b = 42; } }
var_dump(unserialize('O:1:"V":2:{s:1:"a";R:1;s:1:"b";i:1;}'));
var_dump(unserialize('a:2:{i:0;O:1:"W":1:{s:1:"r";R:1;}i:1;i:5;}'));
class U { public $x; function __unserialize(array $d) { $this->x = $d; } }
var_dump(unserialize('O:1:"U":1:{s:1:"x";R:1;}'));
var_dump(unserialize('a:2:{i:0;R:1;i:1;i:2;}'));
class X { public $r; function __wakeup() { unset($this->r); } }
var_dump(unserialize('O:1:"X":1:{s:1:"r";R:1;}'));
class Y { public $r; function __wakeup() { $this->r = null; } }
var_dump(unserialize('a:1:{i:0;O:1:"Y":1:{s:1:"r";R:1;}}'));
class Z { public $r; function __wakeup() { throw new Exception("no"); } }
try { var_dump(unserialize('O:1:"Z":1:{s:1:"r";R:1;}')); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
--EXPECT--
string(7) "changed"
object(V)#1 (2) {
  ["a"]=>
  *RECURSION*
  ["b"]=>
  int(42)
}
string(7) "changed"
object(U)#2 (1) {
  ["x"]=>
  array(1) {
    ["x"]=>
    *RECURSION*
  }
}
array(2) {
  [0]=>
  *RECURSION*
  [1]=>
  int(2)
}
object(X)#3 (0) {
}
NULL
caught no
