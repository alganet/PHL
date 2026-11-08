--TEST--
A subclass's own __debugInfo() is what var_dump() and print_r() show for a native class with a presentation of its own
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class D extends DateTime { public function __debugInfo(): array { return ['mine' => 1]; } }
var_dump(new D('2020-01-01 UTC'));
print_r(new D('2020-01-01 UTC')); echo "\n";
class Q extends SplQueue { public function __debugInfo(): array { return ['n' => count($this), 'parent' => count(parent::__debugInfo())]; } }
$q = new Q; $q->push(1);
var_dump($q);
print_r($q); echo "\n";
class P extends ArrayObject { }
var_dump(new P([1]));
--EXPECT--
object(D)#1 (1) {
  ["mine"]=>
  int(1)
}
D Object
(
    [mine] => 1
)

object(Q)#1 (2) {
  ["n"]=>
  int(1)
  ["parent"]=>
  int(2)
}
Q Object
(
    [n] => 1
    [parent] => 2
)

object(P)#2 (1) {
  ["storage":"ArrayObject":private]=>
  array(1) {
    [0]=>
    int(1)
  }
}
