--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
C::{$expr} fetches the class constant its value names
--FILE--
<?php
const N = "K";
class C {
    const K = 1;
    const AB = 3;
    public static $K = 2;
    static function f() { $k = "K"; return static::{$k}; }
    static function sm() { return "method"; }
}
enum E { case A; }
$k = "K"; $a = "A"; $o = new C;
$m = "sm";
var_dump(C::{$k}, C::{"K"}, C::{N}, C::{$a . "B"}, $o::{$k}, C::f(), E::{$a}, C::$K, C::{$m}());
foreach ([5, 1.5, null, [], new stdClass] as $bad) {
    try {
        C::{$bad};
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
try {
    $x = "X";
    C::{$x};
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
int(1)
int(1)
int(1)
int(3)
int(1)
int(1)
enum(E::A)
int(2)
string(6) "method"
Cannot use value of type int as class constant name
Cannot use value of type float as class constant name
Cannot use value of type null as class constant name
Cannot use value of type array as class constant name
Cannot use value of type object as class constant name
Undefined constant C::X
