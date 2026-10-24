--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
an integer operator casts a float operand outside the int range with php's warning, left operand first
--FILE--
<?php
/* A float operand outside the int range is not a lossy conversion php
 * deprecates: an integer operator (%, &, |, ^, <<, >>, ~) casts it with the
 * "not representable" warning and computes with the wrapped value -- INF and
 * -INF are 0, 1e20 wraps modulo 2^64. */
set_error_handler(function ($n, $s) { echo "  warning: $s\n"; return true; });
$fopOps = [
    'v % 1000' => fn($v) => $v % 1000, '7 % v' => fn($v) => 7 % $v, 'v & 0xFFFF' => fn($v) => $v & 0xFFFF,
    'v | 1' => fn($v) => $v | 1, 'v ^ 3' => fn($v) => $v ^ 3, 'v >> 60' => fn($v) => $v >> 60, '~v' => fn($v) => ~$v,
];
foreach ([1e20, -1e20, 2.0 ** 63, INF, -INF] as $fopV) {
    foreach ($fopOps as $fopN => $fopF) {
        echo var_export($fopV, true), " $fopN\n";
        try {
            $fopR = $fopF($fopV);
            echo '  = ', var_export($fopR, true), "\n";
        } catch (Throwable $e) {
            echo '  ', get_class($e), ': ', $e->getMessage(), "\n";
        }
    }
}
/* php converts the LEFT operand before it looks at the right one */
foreach (['1abc', 'abc'] as $fopS) {
    try {
        $fopR = INF % $fopS;
        echo "INF % '$fopS' = ", var_export($fopR, true), "\n";
    } catch (Throwable $e) {
        echo "INF % '$fopS': ", get_class($e), ': ', $e->getMessage(), "\n";
    }
}
restore_error_handler();
?>
--EXPECT--
1.0E+20 v % 1000
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = 920
1.0E+20 7 % v
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = 7
1.0E+20 v & 0xFFFF
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = 0
1.0E+20 v | 1
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = 7766279631452241921
1.0E+20 v ^ 3
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = 7766279631452241923
1.0E+20 v >> 60
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = 6
1.0E+20 ~v
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  = -7766279631452241921
-1.0E+20 v % 1000
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = -920
-1.0E+20 7 % v
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = 7
-1.0E+20 v & 0xFFFF
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = 0
-1.0E+20 v | 1
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = -7766279631452241919
-1.0E+20 v ^ 3
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = -7766279631452241917
-1.0E+20 v >> 60
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = -7
-1.0E+20 ~v
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  = 7766279631452241919
9.223372036854776E+18 v % 1000
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = -808
9.223372036854776E+18 7 % v
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = 7
9.223372036854776E+18 v & 0xFFFF
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = 0
9.223372036854776E+18 v | 1
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = -9223372036854775807
9.223372036854776E+18 v ^ 3
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = -9223372036854775805
9.223372036854776E+18 v >> 60
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = -8
9.223372036854776E+18 ~v
  warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
  = 9223372036854775807
INF v % 1000
  warning: The float INF is not representable as an int, cast occurred
  = 0
INF 7 % v
  warning: The float INF is not representable as an int, cast occurred
  DivisionByZeroError: Modulo by zero
INF v & 0xFFFF
  warning: The float INF is not representable as an int, cast occurred
  = 0
INF v | 1
  warning: The float INF is not representable as an int, cast occurred
  = 1
INF v ^ 3
  warning: The float INF is not representable as an int, cast occurred
  = 3
INF v >> 60
  warning: The float INF is not representable as an int, cast occurred
  = 0
INF ~v
  warning: The float INF is not representable as an int, cast occurred
  = -1
-INF v % 1000
  warning: The float -INF is not representable as an int, cast occurred
  = 0
-INF 7 % v
  warning: The float -INF is not representable as an int, cast occurred
  DivisionByZeroError: Modulo by zero
-INF v & 0xFFFF
  warning: The float -INF is not representable as an int, cast occurred
  = 0
-INF v | 1
  warning: The float -INF is not representable as an int, cast occurred
  = 1
-INF v ^ 3
  warning: The float -INF is not representable as an int, cast occurred
  = 3
-INF v >> 60
  warning: The float -INF is not representable as an int, cast occurred
  = 0
-INF ~v
  warning: The float -INF is not representable as an int, cast occurred
  = -1
  warning: The float INF is not representable as an int, cast occurred
  warning: A non-numeric value encountered
INF % '1abc' = 0
  warning: The float INF is not representable as an int, cast occurred
INF % 'abc': TypeError: Unsupported operand types: float % string
