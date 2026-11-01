--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A dimension write through a typed property's reference must have room for an array
--FILE--
<?php
class Holder {
    public ?string $text = null;
    public int|false $flag = false;
    public ?array $list = null;
    public static ?int $count = null;
}
$h = new Holder;

$r = &$h->text;
try {
    $r[] = "a";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
try {
    $r["k"][] = "b";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump($r);

$f = &$h->flag;
try {
    $f[] = 1;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}

$c = &Holder::$count;
try {
    $c[] = 1;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}

$l = &$h->list;
$l["k"][] = 1;
$plain = null;
$plain[] = 2;
var_dump($h->list, $plain);
--EXPECT--
Cannot auto-initialize an array inside a reference held by property Holder::$text of type ?string
Cannot auto-initialize an array inside a reference held by property Holder::$text of type ?string
NULL
Cannot auto-initialize an array inside a reference held by property Holder::$flag of type int|false
Cannot auto-initialize an array inside a reference held by property Holder::$count of type ?int
array(1) {
  ["k"]=>
  array(1) {
    [0]=>
    int(1)
  }
}
array(1) {
  [0]=>
  int(2)
}
