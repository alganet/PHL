--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Binding a reference into a typed property checks the variable first
--FILE--
<?php
class T {
    public int $i;
    public ?string $s = null;
    public float $f = 0.0;
}
$o = new T;
$numeric = "123";
$o->i = &$numeric;
var_dump($numeric);
$word = "abc";
try {
    $o->i = &$word;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump($word, $o->i);
$int = 5;
$o->f = &$int;
var_dump($int);
$seven = 7;
$o->s = &$seven;
var_dump($seven);
$none = null;
try {
    $o->i = &$none;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$proxy = (new ReflectionClass(T::class))->newLazyProxy(fn() => new T);
$text = "foobar";
try {
    $proxy->i = &$text;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump((new ReflectionProperty(T::class, 'i'))->isInitialized($proxy));
--EXPECT--
int(123)
Cannot assign string to property T::$i of type int
string(3) "abc"
int(123)
float(5)
string(1) "7"
Cannot assign null to property T::$i of type int
Cannot assign string to property T::$i of type int
bool(false)
