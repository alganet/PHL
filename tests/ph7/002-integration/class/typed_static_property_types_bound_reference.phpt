--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed static property bound by reference types the reference it is bound to
--FILE--
<?php
class Store {
    public static int $count = 0;
    public static ?string $label = null;
    public static int $late;
}
class Shop extends Store {}

$a = 1;
Store::$count = &$a;
try {
    $a = "many";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$a = "7";
var_dump($a, Store::$count);

$b = 2;
Shop::$count = &$b;
try {
    $b = [];
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$a = "loose again";
var_dump($a, $b);

$c = "zz";
try {
    Store::$count = &$c;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump(Store::$count);

function bindLocal() {
    $local = 3;
    Store::$late = &$local;
}
bindLocal();
var_dump(Store::$late);
try {
    Store::$late = "z";
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}

$n = 1;
Store::$label = &$n;
var_dump($n);
$n = 2;
var_dump($n);
--EXPECT--
Cannot assign string to reference held by property Store::$count of type int
int(7)
int(7)
Cannot assign array to reference held by property Store::$count of type int
string(11) "loose again"
int(2)
Cannot assign string to property Store::$count of type int
int(2)
int(3)
Cannot assign string to property Store::$late of type int
string(1) "1"
string(1) "2"
