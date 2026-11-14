--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SplDoublyLinkedList's shift and unshift keep the rest of the list where it is
--DESCRIPTION--
shift() drops the head and unshift() puts one in front without renumbering what
is left (that made a queue's dequeue loop quadratic); indexes, offsets,
iteration, the debug dump and serialization still count from the head.
--FILE--
<?php
$q = new SplQueue;
for ($i = 0; $i < 60000; $i++) { $q->enqueue($i); }
$sum = 0;
for ($i = 0; $i < 59990; $i++) { $sum += $q->dequeue(); }
var_dump($sum, count($q), $q->bottom(), $q->top(), $q[0], $q[9], isset($q[10]));
$q->enqueue('x');
$q->unshift('front');
var_dump($q[0], $q[1], $q[11], count($q));
$q[1] = 'one';
unset($q[2]);
$q->add(0, 'added');
echo implode(',', iterator_to_array($q)), "\n";
print_r($q);
$u = unserialize(serialize($q));
var_dump($u[0], count($u), $u->shift(), $u[0]);
$l = new SplDoublyLinkedList;
for ($i = 0; $i < 5; $i++) { $l->unshift($i); $l->push(-$i); $l->shift(); }
var_dump(iterator_to_array($l), $l->offsetGet(2));
$l->setIteratorMode(SplDoublyLinkedList::IT_MODE_DELETE);
foreach ($l as $k => $v) { echo "$k=$v "; }
var_dump(count($l));
?>
--EXPECT--
int(1799370055)
int(10)
int(59990)
int(59999)
int(59990)
int(59999)
bool(false)
string(5) "front"
int(59990)
string(1) "x"
int(12)
added,front,one,59992,59993,59994,59995,59996,59997,59998,59999,x
SplQueue Object
(
    [flags:SplDoublyLinkedList:private] => 4
    [dllist:SplDoublyLinkedList:private] => Array
        (
            [0] => added
            [1] => front
            [2] => one
            [3] => 59992
            [4] => 59993
            [5] => 59994
            [6] => 59995
            [7] => 59996
            [8] => 59997
            [9] => 59998
            [10] => 59999
            [11] => x
        )

)
string(5) "added"
int(12)
string(5) "added"
string(5) "front"
array(5) {
  [0]=>
  int(0)
  [1]=>
  int(-1)
  [2]=>
  int(-2)
  [3]=>
  int(-3)
  [4]=>
  int(-4)
}
int(-2)
0=0 0=-1 0=-2 0=-3 0=-4 int(0)
