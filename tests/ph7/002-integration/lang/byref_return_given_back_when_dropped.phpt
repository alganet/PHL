--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return whose result is dropped leaves the element it named an ordinary value
--FILE--
<?php
function &elem(array &$a, $k) { return $a[$k]; }
function &deep(array &$a) { return $a['p']['q']; }
function &loc() { $x = [1, 2]; return $x[0]; }
function &gl() { global $G; return $G; }
class Box implements ArrayAccess {
    public $items = [];
    public function &offsetGet($k): mixed { return $this->items[$k]; }
    public function offsetSet($k, $v): void {}
    public function offsetExists($k): bool { return isset($this->items[$k]); }
    public function offsetUnset($k): void {}
    public function &item($k) { return $this->items[$k]; }
}

// Dropped: a copy of the array must not share the element.
$c = ['k' => 1];
elem($c, 'k');
$c2 = $c;
$c2['k'] = 5;
var_dump($c);

// Written through, then dropped.
$d = [];
deep($d);
elem($d, 'p')['r'] = 2;
$d2 = $d;
$d2['p']['r'] = 'changed';
var_dump($d);

// ArrayAccess with a by-reference offsetGet, and a method doing the same.
$b = new Box;
$b['foo']['bar'] = 2;
$b->item('x');
$items = $b->items;
$items['x'] = 'copy';
var_dump($b->items);

// Bound, then unbound: back to an ordinary element.
$e = [1, 2, 3];
$r = &elem($e, 1);
$r = 'R';
unset($r);
$e2 = $e;
$e2[1] = 'E2';
var_dump($e);

// A local, a global: the bound result still works.
$l = &loc();
$l += 10;
var_dump($l);
$G = 'g';
gl();
$g = &gl();
$g = 'via reference';
var_dump($G);
?>
--EXPECT--
array(1) {
  ["k"]=>
  int(1)
}
array(1) {
  ["p"]=>
  array(2) {
    ["q"]=>
    NULL
    ["r"]=>
    int(2)
  }
}
array(2) {
  ["foo"]=>
  array(1) {
    ["bar"]=>
    int(2)
  }
  ["x"]=>
  NULL
}
array(3) {
  [0]=>
  int(1)
  [1]=>
  string(1) "R"
  [2]=>
  int(3)
}
int(11)
string(13) "via reference"
