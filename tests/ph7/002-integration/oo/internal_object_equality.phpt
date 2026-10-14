--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
== on two instances of an internal class compares what php's handler compares
--DESCRIPTION--
php compares two objects of a class with no compare handler by their
property tables alone (zend_std_compare_objects). What an internal object
keeps in its own struct is not a property, so two SplFileInfo, Phar,
DOMDocument, ReflectionNamedType, HashContext, WeakMap or Mt19937 objects
are equal whatever they hold. A class whose handler compares its storage
(ArrayObject, ArrayIterator, SplObjectStorage) or its value (DateTime) still
compares that. Two Closures are never equal.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-objcmp-' . getmypid(); @mkdir($d); file_put_contents("$d/f.txt", "x");
class A { public $p = 1; } class B { public $p = 2; }
$pairs = [
 'ArrayIterator same' => fn() => [new ArrayIterator([1]), new ArrayIterator([1])],
 'ArrayIterator diff' => fn() => [new ArrayIterator([1]), new ArrayIterator([2])],
 'ArrayObject diff' => fn() => [new ArrayObject([1]), new ArrayObject([2])],
 'ArrayObject same' => fn() => [new ArrayObject([1]), new ArrayObject([1])],
 'SplObjectStorage diff' => function() { $a = new SplObjectStorage; $a[new stdClass] = 1; return [$a, new SplObjectStorage]; },
 'SplFixedArray diff' => fn() => [SplFixedArray::fromArray([1]), SplFixedArray::fromArray([2])],
 'SplDoublyLinkedList diff' => function() { $a = new SplDoublyLinkedList; $a->push(1); return [$a, new SplDoublyLinkedList]; },
 'SplStack diff' => function() { $a = new SplStack; $a->push(1); return [$a, new SplStack]; },
 'SplQueue diff' => function() { $a = new SplQueue; $a->push(1); return [$a, new SplQueue]; },
 'SplMinHeap diff' => function() { $a = new SplMinHeap; $a->insert(1); return [$a, new SplMinHeap]; },
 'SplPriorityQueue diff' => function() { $a = new SplPriorityQueue; $a->insert(1, 1); return [$a, new SplPriorityQueue]; },
 'SplFileInfo diff' => fn() => [new SplFileInfo("$d/f.txt"), new SplFileInfo($d)],
 'SplFileObject diff' => fn() => [new SplFileObject("$d/f.txt"), new SplFileObject(__FILE__)],
 'SplTempFileObject' => fn() => [new SplTempFileObject(), new SplTempFileObject(1)],
 'DirectoryIterator diff' => fn() => [new DirectoryIterator($d), new DirectoryIterator(__DIR__)],
 'ArrayIterator wrapped' => fn() => [new IteratorIterator(new ArrayIterator([1])), new IteratorIterator(new ArrayIterator([2]))],
 'LimitIterator diff' => fn() => [new LimitIterator(new ArrayIterator([1,2]), 0, 1), new LimitIterator(new ArrayIterator([3]), 1)],
 'CachingIterator diff' => fn() => [new CachingIterator(new ArrayIterator([1])), new CachingIterator(new ArrayIterator([2]))],
 'Generator' => function() { $g = function() { yield 1; }; return [$g(), $g()]; },
 'DateTime diff' => fn() => [new DateTime('2020-01-01'), new DateTime('2021-01-01')],
 'DateTimeZone diff' => fn() => [new DateTimeZone('UTC'), new DateTimeZone('Europe/Paris')],
 'DatePeriod diff' => fn() => [new DatePeriod(new DateTime('2020-01-01'), new DateInterval('P1D'), 2), new DatePeriod(new DateTime('2021-01-01'), new DateInterval('P2D'), 3)],
 'ReflectionClass diff' => fn() => [new ReflectionClass('A'), new ReflectionClass('B')],
 'ReflectionClass same' => fn() => [new ReflectionClass('A'), new ReflectionClass('A')],
 'ReflectionMethod diff' => fn() => [new ReflectionMethod('ArrayIterator', 'count'), new ReflectionMethod('ArrayIterator', 'key')],
 'ReflectionProperty diff' => fn() => [new ReflectionProperty('A', 'p'), new ReflectionProperty('B', 'p')],
 'ReflectionFunction diff' => fn() => [new ReflectionFunction('strlen'), new ReflectionFunction('count')],
 'ReflectionNamedType diff' => fn() => [(new ReflectionFunction(fn(int $a) => 1))->getParameters()[0]->getType(), (new ReflectionFunction(fn(string $a) => 1))->getParameters()[0]->getType()],
 'ReflectionParameter diff' => fn() => [(new ReflectionFunction(fn(int $a) => 1))->getParameters()[0], (new ReflectionFunction(fn(int $b) => 1))->getParameters()[0]],
 'DOMDocument diff' => function() { $a = new DOMDocument; $a->loadXML('<a/>'); $b = new DOMDocument; $b->loadXML('<b/>'); return [$a, $b]; },
 'DOMElement diff' => function() { $a = new DOMDocument; return [$a->createElement('x'), $a->createElement('y')]; },
 'SimpleXML diff' => fn() => [simplexml_load_string('<a>1</a>'), simplexml_load_string('<a>2</a>')],
 'SimpleXML same' => fn() => [simplexml_load_string('<a>1</a>'), simplexml_load_string('<a>1</a>')],
 'HashContext' => fn() => [hash_init('md5'), hash_init('sha1')],
 'PharData diff' => function() use ($d) { $a = new PharData("$d/a.tar"); $a['x'] = 1; $b = new PharData("$d/b.tar"); $b['y'] = 2; return [$a, $b]; },
 'XMLWriter' => function() { $a = new XMLWriter; $a->openMemory(); return [$a, new XMLWriter]; },
 'Random\Randomizer' => fn() => [new Random\Randomizer(new Random\Engine\Mt19937(1)), new Random\Randomizer(new Random\Engine\Mt19937(2))],
 'Mt19937 diff' => fn() => [new Random\Engine\Mt19937(1), new Random\Engine\Mt19937(2)],
 'WeakMap diff' => function() { $a = new WeakMap; $o = new stdClass; $a[$o] = 1; return [$a, new WeakMap, $o]; },
 'WeakReference diff' => function() { $o1 = new stdClass; $o2 = new stdClass; $o2->x = 1; return [WeakReference::create($o1), WeakReference::create($o2), $o1, $o2]; },
 'Closure' => fn() => [fn() => 1, fn() => 1],
 'Exception diff' => fn() => [new Exception('a'), new Exception('b')],
 'ArrayIterator pos' => function() { $a = new ArrayIterator([1,2]); $a->next(); return [$a, new ArrayIterator([1,2])]; },
 'RecursiveArrayIterator diff' => fn() => [new RecursiveArrayIterator([1]), new RecursiveArrayIterator([2])],
 'SplObjectStorage same' => fn() => [new SplObjectStorage, new SplObjectStorage],
];
foreach ($pairs as $name => $f) {
    try { $p = $f(); echo str_pad($name, 30), ' ', var_export($p[0] == $p[1], true), "\n"; }
    catch (Throwable $e) { echo str_pad($name, 30), ' ', get_class($e), ': ', $e->getMessage(), "\n"; }
}
foreach (glob("$d/*") as $f) @unlink($f); @rmdir($d);
?>
--EXPECT--
ArrayIterator same             true
ArrayIterator diff             false
ArrayObject diff               false
ArrayObject same               true
SplObjectStorage diff          false
SplFixedArray diff             true
SplDoublyLinkedList diff       true
SplStack diff                  true
SplQueue diff                  true
SplMinHeap diff                true
SplPriorityQueue diff          true
SplFileInfo diff               true
SplFileObject diff             true
SplTempFileObject              true
DirectoryIterator diff         true
ArrayIterator wrapped          true
LimitIterator diff             true
CachingIterator diff           true
Generator                      true
DateTime diff                  false
DateTimeZone diff              false
DatePeriod diff                true
ReflectionClass diff           false
ReflectionClass same           true
ReflectionMethod diff          false
ReflectionProperty diff        false
ReflectionFunction diff        false
ReflectionNamedType diff       true
ReflectionParameter diff       false
DOMDocument diff               true
DOMElement diff                true
SimpleXML diff                 false
SimpleXML same                 false
HashContext                    true
PharData diff                  true
XMLWriter                      true
Random\Randomizer              true
Mt19937 diff                   true
WeakMap diff                   true
WeakReference diff             true
Closure                        false
Exception diff                 false
ArrayIterator pos              true
RecursiveArrayIterator diff    false
SplObjectStorage same          true
