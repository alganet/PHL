--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ARRAY_AS_PROPS property access goes through a subclass's overridden offset methods, throws included
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
class A extends ArrayObject {
  function offsetGet($k): mixed { echo "get $k\n"; return parent::offsetGet($k); }
  function offsetSet($k, $v): void { echo "set $k\n"; parent::offsetSet($k, $v); }
  function offsetExists($k): bool { echo "exists $k\n"; return parent::offsetExists($k); }
  function offsetUnset($k): void { echo "unset $k\n"; parent::offsetUnset($k); }
}
$a = new A([], ArrayObject::ARRAY_AS_PROPS);
$a->x = 1; echo $a->x, "\n"; var_dump(isset($a->x)); unset($a->x); var_dump(isset($a->x));
class B extends ArrayObject { function offsetSet($k, $v): void { throw new RuntimeException("no $k"); } }
$b = new B([], ArrayObject::ARRAY_AS_PROPS);
try { $b->y = 2; } catch (RuntimeException $e) { echo "caught ", $e->getMessage(), "\n"; }
var_dump(count($b));
class T extends ArrayObject {
  function offsetGet($k): mixed { if ($k === 'boom') throw new LogicException("get $k"); echo "get $k\n"; return parent::offsetGet($k); }
  function offsetExists($k): bool { if ($k === 'bang') throw new LogicException("exists $k"); echo "exists $k\n"; return parent::offsetExists($k); }
  function offsetSet($k, $v): void { echo "set $k\n"; parent::offsetSet($k, $v); }
}
$t = new T(['a' => 'x', 'z' => 0, 'list' => []], ArrayObject::ARRAY_AS_PROPS);
try { echo "before ", $t->boom, " after\n"; } catch (LogicException $e) { echo "caught ", $e->getMessage(), "\n"; }
function f($t) { return strlen($t->boom); }
try { f($t); } catch (LogicException $e) { echo "caught in caller ", $e->getMessage(), "\n"; }
try { var_dump(isset($t->bang)); } catch (LogicException $e) { echo "caught ", $e->getMessage(), "\n"; }
$t->a .= 'y'; var_dump($t->getArrayCopy()['a']);
var_dump($t->nope ?? 'dflt');
var_dump(empty($t->z), empty($t->a));
$t->list[] = 1; var_dump($t->getArrayCopy()['list']);
class G extends ArrayObject { function offsetGet($k): mixed { return "G:$k"; } }
$g = new G(['k' => 1], ArrayObject::ARRAY_AS_PROPS); echo $g->k, " ", $g->other, "\n"; $g->w = 5; var_dump($g->getArrayCopy());
--EXPECTF--
set x
get x
1
exists x
bool(true)
unset x
exists x
bool(false)
caught no y
int(0)
before caught get boom
caught in caller get boom
caught exists bang
get a
set a
string(2) "xy"
exists nope
string(4) "dflt"
exists z
get z
exists a
get a
bool(true)
bool(false)
get list
array(0) {
}
G:k G:other
array(2) {
  ["k"]=>
  int(1)
  ["w"]=>
  int(5)
}
