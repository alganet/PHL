--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nullsafe chain inside a braced member name ends at the brace
--FILE--
<?php
class Registry {
    public static function __callStatic($name, $args) { return "called $name"; }
}
$missing = null;
$bag = new stdClass();

try {
    Registry::{$missing?->name}();
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}

$bag->{$missing?->name} = "stored";
var_dump($bag);
var_dump($bag->{$missing?->name});

var_dump($missing?->name->deeper(), $missing?->list[0]->item);
var_dump(Registry::{$missing?->name ?? "fallback"}());
--EXPECT--
Error: Method name must be a string
object(stdClass)#1 (1) {
  [""]=>
  string(6) "stored"
}
string(6) "stored"
NULL
NULL
string(15) "called fallback"
