--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array written as a variable or property name is converted while compiling
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
#[AllowDynamicProperties]
class A {}
$a = new A;
echo "runtime\n";
var_dump($a->{[]});
$a->{[1]} = 1;
var_dump(isset($a?->{[1] + [2]}));
unset($a->{array()});
echo ${[]} ?? "no variable\n";
try {
    A::${[]};
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump($a->{(string) 1}, $a->{"x"} ?? "not folded to Array");
?>
--EXPECTF--

Warning: Array to string conversion in %s on line 6

Warning: Array to string conversion in %s on line 7

Warning: Array to string conversion in %s on line 8

Warning: Array to string conversion in %s on line 9

Warning: Array to string conversion in %s on line 10

Warning: Array to string conversion in %s on line 12
runtime

Warning: Undefined property: A::$Array in %s on line 6
NULL
bool(true)
no variable
Access to undeclared static property A::$Array

Warning: Undefined property: A::$1 in %s on line 16
NULL
string(19) "not folded to Array"
