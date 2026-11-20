--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ArrayObject::getIterator() and an ArrayObject over another one walk that object's own storage, live
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
$a = new ArrayObject([1, 2, 3]);
foreach ($a as $k => $v) { echo "$k=$v "; if ($k == 0) $a[] = 4; }
echo "\n";
$b = new ArrayObject(['x' => 1, 'y' => 2, 'z' => 3]);
foreach ($b as $k => $v) { echo "$k=$v "; if ($k == 'x') unset($b['y']); }
echo "\n";
$c = new ArrayObject([1, 2, 3]);
foreach ($c as $k => $v) { echo "$k=$v "; if ($k == 0) $c[2] = 30; }
echo "\n";
$d = new ArrayObject([1, 2]);
$it = $d->getIterator(); $d[] = 3; foreach ($it as $v) echo "$v "; echo "\n";
$e = new ArrayObject([1, 2, 3]);
foreach ($e as $k => $v) { echo "$k=$v "; if ($k == 0) $e->exchangeArray(['p' => 9]); }
echo "\n";
$it = new ArrayIterator([1, 2, 3]);
foreach ($it as $k => $v) { echo "$k=$v "; if ($k == 0) $it[] = 4; }
echo "\n";
$it2 = new ArrayIterator(['x' => 1, 'y' => 2, 'z' => 3]);
foreach ($it2 as $k => $v) { echo "$k=$v "; if ($k == 'x') unset($it2['y']); }
echo "\n";
$a = new ArrayObject([1, 2]); $i1 = $a->getIterator(); $i2 = $a->getIterator(); $i1[] = 5; var_dump(count($a), count($i2));
$a = new ArrayObject(['k' => 1, 'm' => 2]);
$it = $a->getIterator();
var_dump($it);
print_r($it); echo "\n";
var_dump($it->getArrayCopy(), count($it));
$it['n'] = 3; var_dump(isset($a['n']), $a->count());
$c = clone $it; $c['z'] = 9; var_dump(isset($a['z']), count($c));
echo serialize($it), "\n";
class MyIt extends ArrayIterator {}
$b = new ArrayObject([5, 6], 0, 'MyIt');
$i2 = $b->getIterator(); $b[] = 7; foreach ($i2 as $v) echo "$v "; echo get_class($i2), "\n";
$o = new ArrayObject(new ArrayObject([1, 2]));
foreach ($o->getIterator() as $k => $v) echo "$k=$v "; echo "\n";
$a4 = new ArrayObject(["k" => 1]);
$it4 = $a4->getIterator();
$u = unserialize(serialize($it4));
var_dump(get_class($u), count($u), $u->getArrayCopy());
$u['q'] = 2; foreach ($u as $k => $v) echo "$k=$v "; echo "\n";
var_dump($u);
--EXPECTF--
0=1 1=2 2=3 3=4 
x=1 z=3 
0=1 1=2 2=30 
1 2 3 
0=1 
0=1 1=2 2=3 3=4 
x=1 z=3 
int(3)
int(3)
object(ArrayIterator)#11 (1) {
  ["storage":"ArrayIterator":private]=>
  object(ArrayObject)#10 (1) {
    ["storage":"ArrayObject":private]=>
    array(2) {
      ["k"]=>
      int(1)
      ["m"]=>
      int(2)
    }
  }
}
ArrayIterator Object
(
    [storage:ArrayIterator:private] => ArrayObject Object
        (
            [storage:ArrayObject:private] => Array
                (
                    [k] => 1
                    [m] => 2
                )

        )

)

array(2) {
  ["k"]=>
  int(1)
  ["m"]=>
  int(2)
}
int(2)
bool(true)
int(3)
bool(true)
int(4)
O:13:"ArrayIterator":4:{i:0;i:0;i:1;O:11:"ArrayObject":4:{i:0;i:0;i:1;a:4:{s:1:"k";i:1;s:1:"m";i:2;s:1:"n";i:3;s:1:"z";i:9;}i:2;a:0:{}i:3;N;}i:2;a:0:{}i:3;N;}
5 6 7 MyIt

Deprecated: ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants in %s on line 34
0=1 1=2 

Deprecated: ArrayIterator::__unserialize(): Using an object as a backing array for ArrayIterator is deprecated, as it allows violating class constraints and invariants in %s on line 38
string(13) "ArrayIterator"
int(1)
array(1) {
  ["k"]=>
  int(1)
}
k=1 q=2 
object(ArrayIterator)#15 (1) {
  ["storage":"ArrayIterator":private]=>
  object(ArrayObject)#16 (1) {
    ["storage":"ArrayObject":private]=>
    array(2) {
      ["k"]=>
      int(1)
      ["q"]=>
      int(2)
    }
  }
}
