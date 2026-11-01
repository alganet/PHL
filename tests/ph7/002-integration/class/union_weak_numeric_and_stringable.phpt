--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Weak-mode unions take a whole numeric string as int and a Stringable as string
--FILE--
<?php
class Name {
    public function __toString(): string { return "named"; }
}
function intOrBool(int|bool $a) { return $a; }
function stringOrInt(string|int|null $a) { return $a; }
function stringOrBool(string|bool $a) { return $a; }
function intOrFloat(int|float $a) { return $a; }
var_dump(intOrBool("42.0"));
var_dump(intOrBool("7"));
var_dump(intOrBool("1e2"));
var_dump(stringOrInt(new Name));
var_dump(stringOrBool(new Name));
var_dump(intOrFloat("42.0"));
try {
    var_dump(intOrBool(new Name));
} catch (TypeError $e) {
    echo strstr($e->getMessage(), ', called', true), "\n";
}
--EXPECT--
int(42)
int(7)
int(100)
string(5) "named"
string(5) "named"
float(42)
intOrBool(): Argument #1 ($a) must be of type int|bool, Name given
