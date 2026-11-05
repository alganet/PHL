--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A PHP_INT_MIN exponent is too large for bcpow() and BcMath\Number
--INI--
memory_limit=256M
--FILE--
<?php
use BcMath\Number;
// php reads an exponent's MAGNITUDE into a long before it applies the sign, so
// PHP_INT_MIN is "too large" -- even over a zero base, where any other
// negative exponent is the division by zero.
$min = (string) PHP_INT_MIN;
$nextUp = '-9223372036854775807';
foreach ([$min, $nextUp] as $exp) {
    foreach ($exp === $min ? ['0', '-1'] : ['0'] as $base) {
        foreach ([
            'bcpow' => fn() => bcpow($base, $exp, 3),
            '**' => fn() => (string) ((new Number($base)) ** $exp),
            'pow()' => fn() => (string) (new Number($base))->pow($exp),
        ] as $how => $f) {
            try {
                $r = $f();
                echo "$how $base^$exp = ", strlen($r) > 20 ? substr($r, 0, 12) . '...' : $r, "\n";
            } catch (Throwable $t) {
                echo "$how $base^$exp: ", get_class($t), ": ", $t->getMessage(), "\n";
            }
        }
    }
}
--EXPECT--
bcpow 0^-9223372036854775808: ValueError: bcpow(): Argument #2 ($exponent) is too large
** 0^-9223372036854775808: ValueError: exponent is too large
pow() 0^-9223372036854775808: ValueError: BcMath\Number::pow(): Argument #1 ($exponent) exponent is too large
bcpow -1^-9223372036854775808: ValueError: bcpow(): Argument #2 ($exponent) is too large
** -1^-9223372036854775808: ValueError: exponent is too large
pow() -1^-9223372036854775808: ValueError: BcMath\Number::pow(): Argument #1 ($exponent) exponent is too large
bcpow 0^-9223372036854775807: DivisionByZeroError: Negative power of zero
** 0^-9223372036854775807: DivisionByZeroError: Negative power of zero
pow() 0^-9223372036854775807: DivisionByZeroError: Negative power of zero
