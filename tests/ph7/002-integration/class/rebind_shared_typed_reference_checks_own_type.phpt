--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Rebinding a property that shares another typed property's reference checks its own type
--FILE--
<?php
class Pair {
    public int $count = 1;
    public ?int $maybe = null;
    public static iterable $all = [];
    public static ?array $some = null;
}
$p = new Pair;
$p->maybe = &$p->count;
$nothing = null;
$p->maybe = &$nothing;
var_dump($p->maybe, $p->count);

$word = "x";
try {
    $p->maybe = &$word;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}

Pair::$some = &Pair::$all;
Pair::$some = &$unset;
var_dump(Pair::$some, Pair::$all);
--EXPECT--
NULL
int(1)
Cannot assign string to property Pair::$maybe of type ?int
NULL
array(0) {
}
