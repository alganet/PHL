--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach over an IteratorAggregate lets the aggregate go once getIterator() has answered
--FILE--
<?php
/* php keeps only the iterator getIterator() hands back: an aggregate nothing
 * else holds is freed before the loop's first iteration (an intermediate one
 * in a chain too), unless the iterator itself keeps it -- a generator method
 * does. A by-reference walk binding into the aggregate's own store (an
 * ArrayObject) still has it to bind into. */
class AO extends ArrayObject { function __destruct() { echo "ao dtor\n"; } }
$o = new AO([1, 2, 3]); foreach ($o as &$v) { $v *= 10; } unset($v); var_dump($o->getArrayCopy());
foreach (new AO([4, 5]) as $k => $v) echo "$k=$v\n"; echo "after temp\n";
foreach ((function () { return new AO([7, 8]); })() as &$v) { $v++; echo "ref $v\n"; } unset($v); echo "after ref temp\n";
$o = new ArrayObject(['a' => 1]); foreach ($o as $k => &$v) { $v = 'x'; $o['b'] = 2; } unset($v); var_dump($o->getArrayCopy());
$w = new WeakMap; $k1 = new stdClass; $w[$k1] = 1; foreach ($w as $kk => &$vv) { $vv = 5; } unset($vv); var_dump($w[$k1]);
class AggD implements IteratorAggregate { public $d = [1, 2]; function getIterator(): Iterator { return new ArrayIterator($this->d); } function __destruct() { echo "aggd dtor\n"; } }
foreach (new AggD as $v) { echo "v$v\n"; } echo "after agg\n";
$it = (new AggD)->getIterator(); echo "got\n"; foreach ($it as $v) echo "i$v\n";
class It implements Iterator { public $i = 0; function __construct(public $n) {} function __destruct() { echo "it dtor {$this->n}\n"; }
  function current(): mixed { return $this->i; } function key(): mixed { return $this->i; } function next(): void { $this->i++; } function rewind(): void { $this->i = 0; } function valid(): bool { return $this->i < 2; } }
class Agg implements IteratorAggregate { function __construct(public $n) { echo "agg ctor $n\n"; } function __destruct() { echo "agg dtor {$this->n}\n"; } function getIterator(): Iterator { return new It($this->n); } }
class Agg2 implements IteratorAggregate { function __construct(public $n) {} function __destruct() { echo "agg2 dtor {$this->n}\n"; } function getIterator(): Iterator { return new ArrayIterator([1, 2]); } }
class AggGen implements IteratorAggregate { function __construct(public $n) {} function __destruct() { echo "agggen dtor {$this->n}\n"; } function getIterator(): Generator { yield 1; yield $this->n; } }
class Chain implements IteratorAggregate { function __destruct() { echo "chain dtor\n"; } function getIterator(): Traversable { return new Agg('inner'); } }
echo "-- temp\n"; foreach (new Agg('t') as $v) echo "v=$v\n"; echo "after\n";
echo "-- var\n"; $a = new Agg('v'); foreach ($a as $v) echo "v=$v\n"; echo "unset\n"; unset($a); echo "after\n";
echo "-- arrayiter\n"; foreach (new Agg2('t') as $v) echo "v=$v\n"; echo "after\n";
echo "-- gen\n"; foreach (new AggGen('t') as $v) echo "v=$v\n"; echo "after\n";
echo "-- chain\n"; foreach (new Chain as $v) echo "v=$v\n"; echo "after\n";
echo "-- byref\n"; foreach ((function() { return new Agg2('r'); })() as $k => $v) { echo "v=$v\n"; } echo "after\n";
echo "-- break\n"; foreach (new Agg('b') as $v) { echo "v=$v\n"; break; } echo "after\n";
function f() { foreach (new Agg('f') as $v) { echo "v=$v\n"; return 1; } }
echo "-- return\n"; f(); echo "after\n";
echo "-- nested\n"; foreach (new Agg('o') as $x) foreach (new Agg("i$x") as $y) echo "$x/$y\n"; echo "after\n";
echo "end\n";
--EXPECT--
array(3) {
  [0]=>
  int(10)
  [1]=>
  int(20)
  [2]=>
  int(30)
}
0=4
1=5
ao dtor
after temp
ref 8
ref 9
ao dtor
after ref temp
ao dtor
array(2) {
  ["a"]=>
  string(1) "x"
  ["b"]=>
  int(2)
}
int(5)
aggd dtor
v1
v2
after agg
aggd dtor
got
i1
i2
-- temp
agg ctor t
agg dtor t
v=0
v=1
it dtor t
after
-- var
agg ctor v
v=0
v=1
it dtor v
unset
agg dtor v
after
-- arrayiter
agg2 dtor t
v=1
v=2
after
-- gen
v=1
v=t
agggen dtor t
after
-- chain
agg ctor inner
agg dtor inner
chain dtor
v=0
v=1
it dtor inner
after
-- byref
agg2 dtor r
v=1
v=2
after
-- break
agg ctor b
agg dtor b
v=0
it dtor b
after
-- return
agg ctor f
agg dtor f
v=0
it dtor f
after
-- nested
agg ctor o
agg dtor o
agg ctor i0
agg dtor i0
0/0
0/1
it dtor i0
agg ctor i1
agg dtor i1
1/0
1/1
it dtor i1
it dtor o
after
end
