--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subclass of an SPL container shows its own properties to the array cast and the dumps
--FILE--
<?php
/* php's (array) cast and var_export read the ordinary property table of
 * SplObjectStorage, SplDoublyLinkedList, the heaps, SplFileInfo and
 * SplFixedArray (whose elements come first); var_dump and print_r show the
 * object's own properties before the container's state. */
$made = [];
foreach (['SplObjectStorage', 'SplDoublyLinkedList', 'SplMinHeap', 'SplPriorityQueue', 'SplFixedArray', 'SplFileInfo'] as $base) {
    eval("class Sub_$base extends $base { public \$pub = 1; protected \$prot = 2; }");
    $cls = "Sub_$base";
    $made[] = match ($base) { 'SplFixedArray' => new $cls(1), 'SplFileInfo' => new $cls('f'), default => new $cls };
}
foreach ($made as $o) {
    echo get_class($o), ": ", json_encode(array_keys((array)$o)), "\n";
}
var_dump($made[0], $made[4]);
print_r($made[2]);
echo "\n";
var_export($made[1]);
echo "\n";
--EXPECT--
Sub_SplObjectStorage: ["pub","\u0000*\u0000prot"]
Sub_SplDoublyLinkedList: ["pub","\u0000*\u0000prot"]
Sub_SplMinHeap: ["pub","\u0000*\u0000prot"]
Sub_SplPriorityQueue: ["pub","\u0000*\u0000prot"]
Sub_SplFixedArray: [0,"pub","\u0000*\u0000prot"]
Sub_SplFileInfo: ["pub","\u0000*\u0000prot"]
object(Sub_SplObjectStorage)#1 (3) {
  ["pub"]=>
  int(1)
  ["prot":protected]=>
  int(2)
  ["storage":"SplObjectStorage":private]=>
  array(0) {
  }
}
object(Sub_SplFixedArray)#5 (3) {
  [0]=>
  NULL
  ["pub"]=>
  int(1)
  ["prot":protected]=>
  int(2)
}
Sub_SplMinHeap Object
(
    [pub] => 1
    [prot:protected] => 2
    [flags:SplHeap:private] => 0
    [isCorrupted:SplHeap:private] => 
    [heap:SplHeap:private] => Array
        (
        )

)

\Sub_SplDoublyLinkedList::__set_state(array(
   'pub' => 1,
   'prot' => 2,
))
