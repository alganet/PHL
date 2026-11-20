--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An ArrayIterator walks its store with a position of its own, live, and getIterator() walks the ArrayObject's storage
--FILE--
<?php
$ao = new ArrayObject([1,2,3]);
foreach ($ao as $k => $v) { echo "$k=$v "; if ($v == 1) $ao[] = 4; } echo "| append\n";
$ao = new ArrayObject([1,2,3]);
foreach ($ao as $k => $v) { echo "$k=$v "; if ($v == 1) unset($ao[1]); } echo "| unset next\n";
$ao = new ArrayObject([1,2,3]);
foreach ($ao as $k => $v) { echo "$k=$v "; if ($v == 1) $ao[2] = 30; } echo "| overwrite\n";
$ao = new ArrayObject([1,2,3]);
foreach ($ao as $k => $v) { echo "$k=$v "; if ($v == 1) $ao->exchangeArray(['a'=>9,'b'=>8]); } echo "| exchange\n";
$ao = new ArrayObject([1,2]);
foreach ($ao as $a) { foreach ($ao as $b) echo "$a$b "; } echo "| nested\n";
$ao = new ArrayObject([1,2,3]); $it = $ao->getIterator(); $ao[] = 4; foreach ($it as $v) echo "$v "; echo "| getIterator then append\n";
$ao = new ArrayObject([1,2,3]); $it = $ao->getIterator(); foreach ($it as $v) { echo "$v "; if ($v==1) $ao[] = 9; } echo "| it loop append via ao\n";
$ao = new ArrayObject([1,2,3]); $i1 = $ao->getIterator(); $i2 = $ao->getIterator(); $i1->next(); echo $i1->current(), $i2->current(), "| two iterators\n";
$ao = new ArrayObject([1,2,3]); foreach ($ao as $k => &$v) { $v *= 10; if ($k == 0) $ao[] = 7; } unset($v); print_r($ao->getArrayCopy());
$arr = [1,2,3]; $ao = new ArrayObject($arr); foreach ($ao as $v) { echo "$v "; if ($v==1) $ao[] = 5; } echo "| from var\n"; print_r($arr);
$it = new ArrayIterator([1,2,3,4]);
foreach ($it as $a) { foreach ($it as $b) echo "$a$b "; } echo "| nested same iterator\n";
$it = new ArrayIterator(['a'=>1,'b'=>2,'c'=>3]); $it->next(); $c = clone $it; $c->next(); echo $it->key(), $c->key(), "| clone\n";
$it->seek(2); echo $it->current(), "| seek\n";
$it = new ArrayIterator([1,2,3]); $it->rewind(); $it->offsetUnset(0); var_dump($it->valid(), $it->current()); echo "| unset current\n";
$it = new ArrayIterator([3,1,2]); foreach ($it as $k => $v) { echo "$k=$v "; if ($k == 0) $it->asort(); } echo "| sort mid-walk\n";
$r = new RecursiveIteratorIterator(new RecursiveArrayIterator([1,[2,3],[4,[5]]])); foreach ($r as $v) echo $v; echo "| recursive\n";
$ci = new CachingIterator(new ArrayIterator(['x','y','z'])); foreach ($ci as $v) echo $v, $ci->hasNext() ? ',' : ''; echo "| caching\n";
echo implode(',', iterator_to_array(new LimitIterator(new ArrayIterator(range(1,10)), 2, 3), false)), "| limit\n";
function mk() { $ao = new ArrayObject(['p'=>1,'q'=>2]); return $ao->getIterator(); } $g = mk(); foreach ($g as $k => $v) echo "$k=$v "; echo "| owner gone\n";
$ao = new ArrayObject([1,2]); $gi = $ao->getIterator(); echo serialize($gi), "\n";
$ao = new ArrayObject([1,2,3]); $gi = $ao->getIterator(); $gi->next(); unset($ao[1]); var_dump($gi->current()); echo "| unset under iterator\n";
$ao = new ArrayObject([1,2,3]); $gi = $ao->getIterator(); $gi->offsetSet(5, 'five'); print_r($ao->getArrayCopy());
$ai = new ArrayIterator([1,2,3]); foreach ($ai as $k => &$v) { $v *= 2; if ($k == 0) $ai[] = 9; } unset($v); print_r($ai->getArrayCopy());
$x = new ArrayIterator([]); $x[] = 1; var_dump($x->valid(), $x->current());
$ao = new ArrayObject([1,2,3]); foreach ($ao as $k => $v) { if ($k == 0) { $ao->exchangeArray([]); } echo "$k=$v "; } echo "| exchange empty\n";
$a = [1,2,3]; $it = new ArrayIterator($a); foreach ($it as $v) { echo $v; $a[] = 4; } echo "| outside var unaffected\n";
$ao = new ArrayObject([1,2,3]); $n = 0; foreach ($ao as $v) { foreach ($ao as $w) { if ($w == 2 && $n++ == 0) unset($ao[2]); echo "$v$w "; } } echo "| nested unset\n";
--EXPECT--
0=1 1=2 2=3 3=4 | append
0=1 2=3 | unset next
0=1 1=2 2=30 | overwrite
0=1 b=8 | exchange
11 12 21 22 | nested
1 2 3 4 | getIterator then append
1 2 3 9 | it loop append via ao
21| two iterators
Array
(
    [0] => 10
    [1] => 20
    [2] => 30
    [3] => 70
)
1 2 3 5 | from var
Array
(
    [0] => 1
    [1] => 2
    [2] => 3
)
11 12 13 14 | nested same iterator
bb| clone
3| seek
bool(true)
int(2)
| unset current
0=3 2=2 0=3 | sort mid-walk
12345| recursive
x,y,z| caching
3,4,5| limit
p=1 q=2 | owner gone
O:13:"ArrayIterator":4:{i:0;i:0;i:1;O:11:"ArrayObject":4:{i:0;i:0;i:1;a:2:{i:0;i:1;i:1;i:2;}i:2;a:0:{}i:3;N;}i:2;a:0:{}i:3;N;}
int(3)
| unset under iterator
Array
(
    [0] => 1
    [1] => 2
    [2] => 3
    [5] => five
)
Array
(
    [0] => 2
    [1] => 4
    [2] => 6
    [3] => 18
)
bool(true)
int(1)
0=1 | exchange empty
123| outside var unaffected
11 12 21 22 | nested unset
