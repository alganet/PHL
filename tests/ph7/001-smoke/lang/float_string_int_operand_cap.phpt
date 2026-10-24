--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a numeric string that caps to PHP_INT_MAX without loss is an integer operand in silence
--FILE--
<?php
/* A numeric string beyond the int range is read for an integer operator the
 * way php's zend_dval_to_lval_cap reads it: as PHP_INT_MAX. When that int,
 * read back as a double, IS the number -- 2^63, and every spelling that
 * rounds to it -- nothing is lost, so php raises nothing and computes with
 * PHP_INT_MAX. */
foreach (['9223372036854775808', '9223372036854775809', '9.2233720368547758E+18'] as $fsiS) {
    echo json_encode($fsiS), ': ',
        var_export(7 % $fsiS, true), ' ', var_export($fsiS % 1000, true), ' ',
        var_export($fsiS & 255, true), ' ', var_export($fsiS >> 60, true), ' ', var_export(1 | $fsiS, true), "\n";
}
?>
--EXPECT--
"9223372036854775808": 7 807 255 7 9223372036854775807
"9223372036854775809": 7 807 255 7 9223372036854775807
"9.2233720368547758E+18": 7 807 255 7 9223372036854775807
