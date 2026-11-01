--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Binding a typed static property by reference checks the variable against its type
--FILE--
<?php
function &word() {
    static $w = "x";
    return $w;
}
function &digits() {
    static $d = "5";
    return $d;
}
class Counter {
    public static int $n;
    public static ?int $m = 1;
    public static int $k = 0;
    static function bindSelf(&$v) { self::$k = &$v; }
}
class Child extends Counter {}

try {
    Counter::$n = &word();
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
try {
    var_dump(Counter::$n);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump(word());

Counter::$m = &digits();
var_dump(Counter::$m, digits());

$list = [1];
try {
    Counter::bindSelf($list);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$f = 3.0;
Child::$k = &$f;
var_dump(Counter::$k, $f);
--EXPECT--
Cannot assign string to property Counter::$n of type int
Typed static property Counter::$n must not be accessed before initialization
string(1) "x"
int(5)
int(5)
Cannot assign array to property Counter::$k of type int
int(3)
int(3)
