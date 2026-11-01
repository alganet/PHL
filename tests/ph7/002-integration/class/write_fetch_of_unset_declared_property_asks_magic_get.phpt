--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write fetch of a declared property unset() emptied asks __get
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Cell {
    public $store = "6";
    public int $count;
    public function &__get($name) {
        echo "get $name\n";
        return $this->store;
    }
}
$cell = new Cell;
unset($cell->count);
$r = &$cell->count;
var_dump($r, $cell->store);
$r = 9;
var_dump($cell->store);

class Bag {
    public $items = [1];
    public array $list = [];
    public $loose = 3;
    public function __get($name) {
        echo "get $name\n";
        return $this->items;
    }
}
$bag = new Bag;
unset($bag->list, $bag->loose);
$bag->list[] = 2;
$bag->loose[] = 5;
$s = &$bag->loose;
var_dump($bag);

class Plain {
    public array $list = [];
}
$p = new Plain;
unset($p->list);
$p->list[] = 1;
var_dump($p);
--EXPECTF--
get count
int(6)
int(6)
int(9)
get list

Notice: Indirect modification of overloaded property Bag::$list has no effect in %s on line 28
get loose

Notice: Indirect modification of overloaded property Bag::$loose has no effect in %s on line 29
get loose

Notice: Indirect modification of overloaded property Bag::$loose has no effect in %s on line 30
object(Bag)#2 (1) {
  ["items"]=>
  array(1) {
    [0]=>
    int(1)
  }
  ["list"]=>
  uninitialized(array)
}
object(Plain)#3 (1) {
  ["list"]=>
  array(1) {
    [0]=>
    int(1)
  }
}
