--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A dimension write to a typed property holding null or false must have room for an array
--FILE--
<?php
class Slots {
    public ?string $name = null;
    public int|false $flag = false;
    public ?array $list = null;
    public $loose = null;
    public static ?string $label = null;
    public static string|false $mark = false;
    public static ?array $items = null;
}
$s = new Slots;
try {
    $s->name[] = "x";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
try {
    $s->flag["k"] = 1;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
try {
    Slots::$label[] = "x";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
try {
    Slots::$mark[] = "x";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$s->list[] = 1;
$s->loose["a"] = 2;
Slots::$items[] = 3;
var_dump($s, Slots::$label, Slots::$mark, Slots::$items);
--EXPECT--
Cannot auto-initialize an array inside property Slots::$name of type ?string
Cannot auto-initialize an array inside property Slots::$flag of type int|false
Cannot auto-initialize an array inside property Slots::$label of type ?string
Cannot auto-initialize an array inside property Slots::$mark of type string|false
object(Slots)#1 (4) {
  ["name"]=>
  NULL
  ["flag"]=>
  bool(false)
  ["list"]=>
  array(1) {
    [0]=>
    int(1)
  }
  ["loose"]=>
  array(1) {
    ["a"]=>
    int(2)
  }
}
NULL
bool(false)
array(1) {
  [0]=>
  int(3)
}
