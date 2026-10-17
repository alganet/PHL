--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ArrayObject's and ArrayIterator's __debugInfo() declare php's tentative array return
--DESCRIPTION--
php's stubs give every SPL `__debugInfo()` a tentative `array` return type,
which Reflection reports and the export prints as `Tentative return [ array ]`.
ArrayObject's and ArrayIterator's -- and through it RecursiveArrayIterator's --
declared none here.
--FILE--
<?php
foreach (['ArrayObject', 'ArrayIterator', 'RecursiveArrayIterator', 'SplObjectStorage', 'SplDoublyLinkedList', 'SplHeap'] as $c) {
    $m = new ReflectionMethod($c, '__debugInfo');
    echo $c, ' ', var_export($m->hasTentativeReturnType(), true), ' ', $m->getTentativeReturnType(), "\n";
}
$lines = explode("\n", (string) new ReflectionMethod('ArrayObject', '__debugInfo'));
echo implode("\n", array_slice($lines, 0, 6)), "\n";
--EXPECT--
ArrayObject true array
ArrayIterator true array
RecursiveArrayIterator true array
SplObjectStorage true array
SplDoublyLinkedList true array
SplHeap true array
Method [ <internal:SPL> public method __debugInfo ] {

  - Parameters [0] {
  }
  - Tentative return [ array ]
}
