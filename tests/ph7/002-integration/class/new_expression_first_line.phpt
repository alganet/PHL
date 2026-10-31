--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new expression written across lines reports its first line
--FILE--
<?php
abstract class Abs {}
interface Iface {}

$cases = [
    'undefined class' => fn() => new Missing(
        1,
        2
    ),
    'abstract class' => fn() => new Abs(
        1
    ),
    'interface' => fn() => new Iface(
        1
    ),
    'anonymous class constructor' => fn() => new class(
        1
    ) {
        function __construct($a) { throw new Exception('ctor'); }
    },
];
foreach ($cases as $what => $case) {
    try {
        $case();
    } catch (Throwable $e) {
        $t = $e->getTrace();
        echo $what, ': line ', $e->getLine(), $t && isset($t[0]['line']) ? ', called on line ' . $t[0]['line'] : '', "\n";
    }
}
?>
--EXPECT--
undefined class: line 6, called on line 24
abstract class: line 10, called on line 24
interface: line 13, called on line 24
anonymous class constructor: line 19, called on line 16
