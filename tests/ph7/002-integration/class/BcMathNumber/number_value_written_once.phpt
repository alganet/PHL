--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A BcMath\Number value is written once
--FILE--
<?php
use BcMath\Number;
// The value is readonly: a constructor or __unserialize() called again on a
// Number that already holds one is a write to it.
function attempt(string $label, callable $f): void {
    try {
        $f();
        echo "$label: written\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
$n = new Number('12.50');
attempt('__construct("3")', fn() => $n->__construct('3'));
attempt('__construct(3)', fn() => $n->__construct(3));
// php checks the argument's type first, the readonly value next, and the
// string's form last.
attempt('__construct("x")', fn() => $n->__construct('x'));
attempt('__construct([])', fn() => $n->__construct([]));
attempt('__unserialize(value 5)', fn() => $n->__unserialize(['value' => '5']));
attempt('__unserialize(value x)', fn() => $n->__unserialize(['value' => 'x']));
// a payload with no usable value is refused before the readonly question
attempt('__unserialize([])', fn() => $n->__unserialize([]));
echo $n, " scale ", $n->scale, "\n";
--EXPECT--
__construct("3"): Error: Cannot modify readonly property BcMath\Number::$value
__construct(3): Error: Cannot modify readonly property BcMath\Number::$value
__construct("x"): Error: Cannot modify readonly property BcMath\Number::$value
__construct([]): TypeError: BcMath\Number::__construct(): Argument #1 ($num) must be of type string|int, array given
__unserialize(value 5): Error: Cannot modify readonly property BcMath\Number::$value
__unserialize(value x): Error: Cannot modify readonly property BcMath\Number::$value
__unserialize([]): Exception: Invalid serialization data for BcMath\Number object
12.50 scale 2
