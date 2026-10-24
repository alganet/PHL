--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over an Iterator is refused, except where php's own iterator walks by reference
--FILE--
<?php
class FbIter implements Iterator {
    private $i = 0;
    function current(): mixed { return $this->i; }
    function key(): mixed { return $this->i; }
    function next(): void { $this->i++; }
    function rewind(): void { $this->i = 0; }
    function valid(): bool { return $this->i < 2; }
}
class FbAgg implements IteratorAggregate { function getIterator(): Iterator { echo "[getIterator]"; return new SplObjectStorage; } }
class FbArrAgg implements IteratorAggregate { function getIterator(): Iterator { return new ArrayIterator([1, 2]); } }
class FbGenAgg implements IteratorAggregate { function getIterator(): Generator { yield 1; } }
class FbArrIt extends ArrayIterator { function current(): mixed { return parent::current(); } }
class FbPlainArrIt extends ArrayIterator {}
$fb_cases = [
    'user Iterator' => fn() => new FbIter,
    'aggregate -> SplObjectStorage' => fn() => new FbAgg,
    'aggregate -> ArrayIterator' => fn() => new FbArrAgg,
    'ArrayIterator' => fn() => new ArrayIterator([1, 2]),
    'ArrayObject' => fn() => new ArrayObject([1, 2]),
    'ArrayIterator subclass' => fn() => new FbPlainArrIt([1]),
    'ArrayIterator overriding current' => fn() => new FbArrIt([1]),
    'SplDoublyLinkedList' => function () { $l = new SplDoublyLinkedList; $l->push(1); return $l; },
    'SplFixedArray' => fn() => SplFixedArray::fromArray([1]),
    'SplMinHeap' => function () { $h = new SplMinHeap; $h->insert(1); return $h; },
    'empty SplMinHeap' => fn() => new SplMinHeap,
    'SplPriorityQueue' => function () { $q = new SplPriorityQueue; $q->insert(1, 1); return $q; },
    'generator' => fn() => (function () { yield 1; })(),
    'by-ref generator' => fn() => (function &() { $x = 1; yield $x; })(),
    'aggregate -> generator' => fn() => new FbGenAgg,
    'DatePeriod' => fn() => new DatePeriod(new DateTime('2020-01-01'), new DateInterval('P1D'), 1),
    'IteratorIterator' => fn() => new IteratorIterator(new ArrayIterator([1])),
    'WeakMap' => function () { global $fb_key; $fb_key = new stdClass; $m = new WeakMap; $m[$fb_key] = 1; return $m; },
    'stdClass' => function () { $o = new stdClass; $o->a = 1; return $o; },
];
foreach ($fb_cases as $fb_name => $fb_make) {
    $fb_o = $fb_make();
    echo $fb_name, ": ";
    try {
        foreach ($fb_o as $fb_k => &$fb_v) echo is_object($fb_k) ? "object " : "$fb_k ";
        unset($fb_v);
        echo "walked";
    } catch (Throwable $fb_e) {
        echo get_class($fb_e), ": ", $fb_e->getMessage();
    }
    echo "\n";
}
function fb_inner() { foreach (new SplQueue as &$v) {} echo "not reached\n"; }
function fb_outer() { try { fb_inner(); } catch (Error $e) { echo "caught from line ", $e->getLine(), "\n"; } }
fb_outer();
--EXPECT--
user Iterator: Error: An iterator cannot be used with foreach by reference
aggregate -> SplObjectStorage: [getIterator]Error: An iterator cannot be used with foreach by reference
aggregate -> ArrayIterator: 0 1 walked
ArrayIterator: 0 1 walked
ArrayObject: 0 1 walked
ArrayIterator subclass: 0 walked
ArrayIterator overriding current: Error: An iterator cannot be used with foreach by reference
SplDoublyLinkedList: Error: An iterator cannot be used with foreach by reference
SplFixedArray: Error: An iterator cannot be used with foreach by reference
SplMinHeap: Error: An iterator cannot be used with foreach by reference
empty SplMinHeap: Error: An iterator cannot be used with foreach by reference
SplPriorityQueue: Error: An iterator cannot be used with foreach by reference
generator: Exception: You can only iterate a generator by-reference if it declared that it yields by-reference
by-ref generator: 0 walked
aggregate -> generator: Exception: You can only iterate a generator by-reference if it declared that it yields by-reference
DatePeriod: Error: An iterator cannot be used with foreach by reference
IteratorIterator: Error: An iterator cannot be used with foreach by reference
WeakMap: object walked
stdClass: a walked
caught from line 48
