--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An SPL container's serialize() and debug views leave an uninitialized typed property out
--FILE--
<?php
// An SPL container's members are php's property table, where an uninitialized
// typed property has no entry: serialize() and the debug views leave it out.
class FA extends SplFixedArray { public int $y; public $z = 2; }
class AO extends ArrayObject { public int $y; public $z = 2; }
class AI extends ArrayIterator { public int $y; }
class ST extends SplStack { public int $y; public $z = 3; }
class OS extends SplObjectStorage { public ?string $y; }
class HP extends SplMinHeap { public int $y; }
class PQ extends SplPriorityQueue { public int $y; }
foreach ([new FA(1), new AO([1]), new AI([1]), new ST, new OS, new HP, new PQ] as $o) {
    echo serialize($o), "\n";
    var_dump($o);
}
$a = new AO([1]); $a->y = 5;
echo serialize($a), "\n";
var_dump(unserialize(serialize($a)));
--EXPECT--
O:2:"FA":2:{i:0;N;s:1:"z";i:2;}
object(FA)#1 (2) {
  [0]=>
  NULL
  ["z"]=>
  int(2)
}
O:2:"AO":4:{i:0;i:0;i:1;a:1:{i:0;i:1;}i:2;a:1:{s:1:"z";i:2;}i:3;N;}
object(AO)#2 (2) {
  ["z"]=>
  int(2)
  ["storage":"ArrayObject":private]=>
  array(1) {
    [0]=>
    int(1)
  }
}
O:2:"AI":4:{i:0;i:0;i:1;a:1:{i:0;i:1;}i:2;a:0:{}i:3;N;}
object(AI)#3 (1) {
  ["storage":"ArrayIterator":private]=>
  array(1) {
    [0]=>
    int(1)
  }
}
O:2:"ST":3:{i:0;i:6;i:1;a:0:{}i:2;a:1:{s:1:"z";i:3;}}
object(ST)#4 (3) {
  ["z"]=>
  int(3)
  ["flags":"SplDoublyLinkedList":private]=>
  int(6)
  ["dllist":"SplDoublyLinkedList":private]=>
  array(0) {
  }
}
O:2:"OS":2:{i:0;a:0:{}i:1;a:0:{}}
object(OS)#5 (1) {
  ["storage":"SplObjectStorage":private]=>
  array(0) {
  }
}
O:2:"HP":2:{i:0;a:0:{}i:1;a:2:{s:5:"flags";i:0;s:13:"heap_elements";a:0:{}}}
object(HP)#6 (3) {
  ["flags":"SplHeap":private]=>
  int(0)
  ["isCorrupted":"SplHeap":private]=>
  bool(false)
  ["heap":"SplHeap":private]=>
  array(0) {
  }
}
O:2:"PQ":2:{i:0;a:0:{}i:1;a:2:{s:5:"flags";i:1;s:13:"heap_elements";a:0:{}}}
object(PQ)#7 (3) {
  ["flags":"SplPriorityQueue":private]=>
  int(1)
  ["isCorrupted":"SplPriorityQueue":private]=>
  bool(false)
  ["heap":"SplPriorityQueue":private]=>
  array(0) {
  }
}
O:2:"AO":4:{i:0;i:0;i:1;a:1:{i:0;i:1;}i:2;a:2:{s:1:"y";i:5;s:1:"z";i:2;}i:3;N;}
object(AO)#5 (3) {
  ["y"]=>
  int(5)
  ["z"]=>
  int(2)
  ["storage":"ArrayObject":private]=>
  array(1) {
    [0]=>
    int(1)
  }
}
