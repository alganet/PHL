--TEST--
round() at precision 0 returns an integral float unchanged, even past 2^52
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
var_dump(round((float) 9003241321073828));
var_dump(round((float) -9003241321073828));
$n = 9003241321073828;
var_dump(round((float) $n), round(-(float) $n));
foreach ([9003241321073828.0, -9003241321073828.0, 4503599627370497.0, 2.0**53 + 2, 1e17, 1.0, -1.0, 2.5, -2.5, 9007199254740993.0] as $v) {
    var_dump(round($v), round($v, 0, PHP_ROUND_HALF_EVEN), round($v, 0, RoundingMode::PositiveInfinity), round($v, -1));
}
?>
--EXPECT--
float(9003241321073828)
float(-9003241321073828)
float(9003241321073828)
float(-9003241321073828)
float(9003241321073828)
float(9003241321073828)
float(9003241321073828)
float(9003241321073830)
float(-9003241321073828)
float(-9003241321073828)
float(-9003241321073828)
float(-9003241321073830)
float(4503599627370497)
float(4503599627370497)
float(4503599627370497)
float(4503599627370500)
float(9007199254740994)
float(9007199254740994)
float(9007199254740994)
float(9007199254740990)
float(1.0E+17)
float(1.0E+17)
float(1.0E+17)
float(1.0E+17)
float(1)
float(1)
float(1)
float(0)
float(-1)
float(-1)
float(-1)
float(-0)
float(3)
float(2)
float(3)
float(0)
float(-3)
float(-2)
float(-2)
float(-0)
float(9007199254740992)
float(9007199254740992)
float(9007199254740992)
float(9007199254740990)
