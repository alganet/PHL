--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
pow() takes a BcMath\Number the way the ** operator does
--FILE--
<?php
use BcMath\Number;
// pow() IS the ** operator: a BcMath\Number on either side answers the pair.
$three = new Number('3');
foreach ([[$three, 4], [2, $three], [new Number('1.5'), '2'], [$three, new Number('2')], [$three, -2]] as [$b, $e]) {
    $viaFn = pow($b, $e);
    $viaOp = $b ** $e;
    echo get_debug_type($viaFn), " ", $viaFn, " ", var_export($viaFn == $viaOp, true), "\n";
}
// and refuses what the operator refuses, with the operator's errors
foreach ([[$three, []], [$three, 'twelve'], [new Number('0'), -1]] as [$b, $e]) {
    try {
        pow($b, $e);
    } catch (Throwable $t) {
        echo get_class($t), ": ", $t->getMessage(), "\n";
    }
}
var_dump(pow(2, 10), pow(-8, 1 / 3));
--EXPECT--
BcMath\Number 81 true
BcMath\Number 8 true
BcMath\Number 2.25 true
BcMath\Number 9 true
BcMath\Number 0.1111111111 true
TypeError: Unsupported operand types: BcMath\Number ** array
ValueError: Right string operand cannot be converted to BcMath\Number
DivisionByZeroError: Negative power of zero
int(1024)
float(NAN)
