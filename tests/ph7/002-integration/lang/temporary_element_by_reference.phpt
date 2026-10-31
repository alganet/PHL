--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An element of a temporary cannot be passed by reference
--FILE--
<?php
class C {
    const K = [1];
    function m(&$r) { return "method ran"; }
}
$byRef = function (&$r) { return "closure ran"; };
$variadic = function (&...$r) { return "variadic ran"; };
$gen = function (&$r) { yield 1; };
$name = 'strtoupper';
$a = [1];
$o = new stdClass;
$o->p = [1];

$calls = [
    'array literal'   => fn() => $byRef([0, 1][0]),
    'parenthesised'   => fn() => $byRef(([0, 1][0])),
    'string literal'  => fn() => $byRef("abc"[0]),
    'class constant'  => fn() => $byRef(C::K[0]),
    'nested'          => fn() => $byRef([[0]][0][0]),
    'method'          => fn() => (new C)->m([0][0]),
    'variadic'        => fn() => $variadic($a[0], [0][0]),
    'named'           => fn() => $byRef(r: [0][0]),
    'generator'       => fn() => $gen([0][0]),
    'by value'        => fn() => (function ($v) { return "by value ran"; })([0][0]),
    'variable'        => fn() => $byRef($a[0]),
    'property'        => fn() => $byRef($o->p[0]),
    'call result'     => fn() => $byRef((function () { return [1]; })()[0]),
];
foreach ($calls as $what => $call) {
    try {
        $r = $call();
        echo $what, ': ', is_string($r) ? $r : get_class($r), "\n";
    } catch (Error $e) {
        echo $what, ': ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
array literal: Cannot use temporary expression in write context
parenthesised: Cannot use temporary expression in write context
string literal: Cannot use temporary expression in write context
class constant: Cannot use temporary expression in write context
nested: Cannot use temporary expression in write context
method: Cannot use temporary expression in write context
variadic: Cannot use temporary expression in write context
named: Cannot use temporary expression in write context
generator: Cannot use temporary expression in write context
by value: by value ran
variable: closure ran
property: closure ran
call result: closure ran
