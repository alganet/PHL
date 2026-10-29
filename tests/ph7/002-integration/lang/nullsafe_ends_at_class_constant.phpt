--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nullsafe short-circuit stops at a class constant's or `::class`'s operand, not at a static call's or property's
--FILE--
<?php
class K { const C = 5; public static $p = 6; public static function f() { return 7; } }
class H { public $b = 'K'; }
$a = new H;
var_dump($a?->b::C, $a?->b::$p, $a?->b::f());
$a = null;
var_dump($a?->b::$p, $a?->b::f());
foreach (['C', 'class', 'callC'] as $what) {
    try {
        var_dump(match ($what) {
            'C' => $a?->b::C,
            'class' => $a?->b::class,
            'callC' => $a?->b()::C,
        });
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
int(5)
int(6)
int(7)
NULL
NULL
Error: Class name must be a valid object or a string
TypeError: Cannot use "::class" on null
Error: Class name must be a valid object or a string
