--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call written across lines stands on the line its callee is named on
--FILE--
<?php
namespace N;

class A {
    function b() { throw new \Exception('b'); }
    static function s() { throw new \Exception('s'); }
}
class C {
    function __construct() { throw new \Exception('ctor'); }
}
function f() { throw new \Exception('f'); }

$o = new A;
$m = 'b';
$s = 's';
$f = 'N\f';
$c = 'N\C';
$cases = [
    'function' => function () {
        f
        (
        );
    },
    'qualified function' => function () {
        \N\f
        ();
    },
    'namespace-relative function' => function () {
        namespace\f
        ();
    },
    'variable callee' => function () use ($f) {
        $f
        ();
    },
    'string callee' => function () {
        'N\f'
        ();
    },
    'method' => function () use ($o) {
        $o
        ->
        b
        ();
    },
    'nullsafe method' => function () use ($o) {
        $o?->
        b
        ();
    },
    'variable method' => function () use ($o, $m) {
        $o->
        $m
        ();
    },
    'braced method' => function () use ($o) {
        $o->{
        'b'
        }
        ();
    },
    'static method' => function () {
        A
        ::
        s
        ();
    },
    'variable static method' => function () use ($s) {
        A::
        $s
        ();
    },
    'new' => function () {
        new
        C
        ();
    },
    'new without arguments' => function () {
        new
        C;
    },
    'new of a variable' => function () use ($c) {
        new
        $c
        ();
    },
    'undefined function' => function () {
        nope
        (
        1);
    },
    'undefined method' => function () use ($o) {
        $o->
        nope
        (1);
    },
    'method on null' => function () {
        $x = null;
        $x
        ->
        b
        ();
    },
    'undefined class' => function () {
        new
        Nope
        (1);
    },
];
foreach ($cases as $what => $case) {
    try {
        $case();
    } catch (\Throwable $e) {
        $t = $e->getTrace();
        $at = $e->getMessage() === 'ctor' || strlen($e->getMessage()) === 1 ? $t[0]['line'] : $e->getLine();
        echo $what, ': ', $at, "\n";
    }
}
?>
--EXPECT--
function: 20
qualified function: 25
namespace-relative function: 29
variable callee: 34
string callee: 38
method: 43
nullsafe method: 48
variable method: 53
braced method: 58
static method: 65
variable static method: 70
new: 75
new without arguments: 80
new of a variable: 84
undefined function: 88
undefined method: 94
method on null: 101
undefined class: 106
