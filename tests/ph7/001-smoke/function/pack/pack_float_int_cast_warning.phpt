--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
pack() warns, as php's cast does, when an integer code is handed a float outside the int range
--FILE--
<?php
/* pack() reads an integer code's argument the way php's zval_get_long does:
 * a float outside the int range is cast with php's warning (and the cast's
 * wrapped value), while a numeric STRING saturates in silence. */
set_error_handler(function ($n, $s) { echo "warning: $s\n"; return true; });
echo bin2hex(pack('N2c', INF, 1.5e19, NAN)), "\n";
echo bin2hex(pack('q', -1e19)), "\n";
echo bin2hex(pack('nvJ', 70000.5, -1.0, 2.0 ** 63)), "\n";
echo bin2hex(pack('q', '1e300')), "\n";
echo bin2hex(pack('d', INF)), "\n";
restore_error_handler();
?>
--EXPECT--
warning: The float INF is not representable as an int, cast occurred
warning: The float 1.5E+19 is not representable as an int, cast occurred
warning: The float NAN is not representable as an int, cast occurred
00000000cedc000000
warning: The float -1.0E+19 is not representable as an int, cast occurred
00001876fbdc3875
warning: The float 9.223372036854776E+18 is not representable as an int, cast occurred
1170ffff8000000000000000
ffffffffffffff7f
000000000000f07f
