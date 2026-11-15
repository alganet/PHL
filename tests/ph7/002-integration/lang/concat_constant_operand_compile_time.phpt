--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant operand of . is made a string when the file compiles
--INI--
display_errors=1
log_errors=0
precision=14
--FILE--
<?php
// php's compiler converts a literal, an engine constant or a folded
// expression to a string where it is an operand of `.`, under the precision
// set when the file was compiled; a variable or a user constant is converted
// when it runs. A folded NAN warns while compiling, ahead of all output.
echo "start\n";
const UC = 0.1;
ini_set('precision', 17);
$f = 0.1;
echo 'x' . 0.1, '|', 0.1 . 'y', '|', 'x' . $f, '|', 'u' . UC, "\n";
echo 'p' . M_PI, '|', 'i' . PHP_INT_MAX, '|', 'b' . true . false . null, '|', 'n' . -0.0, "\n";
echo 'f' . (0.1 + 0.2), '|', 'd' . 1/3, '|', 'm' . -1.5e-7, '|', 'w' . 2 ** 0.5, "\n";
echo 1.1 . 2.2, '|', (1.1 . 2.2) . 3.3, '|', 'inf' . INF . -INF, "\n";
$s = 'q'; $s .= 0.1; echo $s, '|', "i{$f}", '|', 'c' . (string)0.1, "\n";
echo 'nan' . NAN, "\n";
ini_set('precision', 3);
echo 'x' . 0.123456, '|', 'x' . $f, "\n";
?>
--EXPECTF--

Warning: unexpected NAN value was coerced to string in %s on line 15
start
x0.1|0.1y|x0.10000000000000001|u0.10000000000000001
p3.1415926535898|i9223372036854775807|b1|n-0
f0.3|d0.33333333333333|m-1.5E-7|w1.4142135623731
1.12.2|1.12.23.3|infINF-INF
q0.10000000000000001|i0.10000000000000001|c0.10000000000000001
nanNAN
x0.123456|x0.1
