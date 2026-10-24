--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SplFixedArray reads an integral float offset as its int, and one outside the int range with php's cast warning
--FILE--
<?php
/* SplFixedArray reads a float offset as an array key reads one: an integral
 * float is its int, and one outside the int range is php's cast warning and the
 * wrapped int (INF is 0) -- here an ordinary in- or out-of-bounds index. */
set_error_handler(function ($n, $s) { echo "  warning: $s\n"; return true; });
$sfaA = SplFixedArray::fromArray(['zero', 'one']);
foreach ([1.0, 0.0, -0.0, INF, -INF, 1e20] as $sfaK) {
    echo var_export($sfaK, true), "\n";
    try {
        $sfaR = $sfaA[$sfaK];
        echo '  read ', var_export($sfaR, true), "\n";
    } catch (Throwable $e) {
        echo '  read ', get_class($e), ': ', $e->getMessage(), "\n";
    }
    echo '  isset ', var_export(isset($sfaA[$sfaK]), true), "\n";
}
restore_error_handler();
?>
--EXPECT--
1.0
  read 'one'
  isset true
0.0
  read 'zero'
  isset true
-0.0
  read 'zero'
  isset true
INF
  warning: The float INF is not representable as an int, cast occurred
  read 'zero'
  isset   warning: The float INF is not representable as an int, cast occurred
true
-INF
  warning: The float -INF is not representable as an int, cast occurred
  read 'zero'
  isset   warning: The float -INF is not representable as an int, cast occurred
true
1.0E+20
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  read OutOfBoundsException: Index invalid or out of range
  isset   warning: The float 1.0E+20 is not representable as an int, cast occurred
false
