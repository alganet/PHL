--TEST--
foreach over an SplDoublyLinkedList walks a cursor of its own, with the mode it started in
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
$l = new SplDoublyLinkedList();
foreach ([1, 2, 3, 4] as $v) $l->push($v);

echo "-- the walk and the object's own cursor are apart\n";
$l->rewind();
foreach ($l as $k => $v) {
    echo "$k=>$v own=", var_export($l->current(), true), "\n";
    $l->next();
}
echo "own after: ", var_export($l->current(), true), "\n";

echo "-- the mode is taken when the walk starts\n";
foreach ($l as $k => $v) {
    $l->setIteratorMode(SplDoublyLinkedList::IT_MODE_LIFO);
    echo "$k=>$v\n";
}
foreach ($l as $k => $v) {
    $l->setIteratorMode(SplDoublyLinkedList::IT_MODE_FIFO | SplDoublyLinkedList::IT_MODE_DELETE);
    echo "$k=>$v\n";
}
var_dump(count($l));

echo "-- a consuming walk, both directions\n";
foreach ($l as $k => $v) echo "$k=>$v\n";
var_dump(count($l));
$s = new SplStack();
foreach ([1, 2, 3] as $v) $s->push($v);
$s->setIteratorMode(SplDoublyLinkedList::IT_MODE_LIFO | SplDoublyLinkedList::IT_MODE_DELETE);
foreach ($s as $k => $v) echo "$k=>$v\n";
var_dump(count($s));

echo "-- nested walks are independent\n";
$q = new SplQueue();
foreach (['a', 'b'] as $v) $q->push($v);
foreach ($q as $x) foreach ($q as $y) echo $x, $y, " ";
echo "\n";

echo "-- an aggregate handing one back walks it the same way\n";
$agg = new class($q) implements IteratorAggregate {
    function __construct(private SplQueue $q) {}
    function getIterator(): Iterator { return $this->q; }
};
foreach ($agg as $k => $v) { $q->setIteratorMode(SplDoublyLinkedList::IT_MODE_DELETE); echo "$k=>$v\n"; }
var_dump(count($q));

echo "-- an overridden iterator method walks the object itself\n";
class D extends SplDoublyLinkedList { function current(): mixed { return 'D' . parent::current(); } }
$d = new D;
$d->push(1);
$d->push(2);
foreach ($d as $k => $v) { echo "$k=>$v\n"; $d->setIteratorMode(SplDoublyLinkedList::IT_MODE_LIFO); }
--EXPECT--
-- the walk and the object's own cursor are apart
0=>1 own=1
1=>2 own=2
2=>3 own=3
3=>4 own=4
own after: NULL
-- the mode is taken when the walk starts
0=>1
1=>2
2=>3
3=>4
3=>4
2=>3
1=>2
0=>1
int(4)
-- a consuming walk, both directions
0=>1
0=>2
0=>3
0=>4
int(0)
2=>3
1=>2
0=>1
int(0)
-- nested walks are independent
aa ab ba bb 
-- an aggregate handing one back walks it the same way
0=>a
1=>b
int(2)
-- an overridden iterator method walks the object itself
0=>D1
