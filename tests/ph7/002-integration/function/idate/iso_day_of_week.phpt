--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
idate('N') is the ISO-8601 day of the week, 1 for Monday to 7 for Sunday
--INI--
date.timezone=UTC
--FILE--
<?php
/* php 8.2 taught idate() the 'N' token date() already had. This engine still
 * refused it as "Unrecognized date format token". */
for ($idnD = 0; $idnD < 7; $idnD++) {
    $idnT = mktime(12, 0, 0, 11, 2 + $idnD, 2026);
    echo date('D', $idnT), ' ', var_export(idate('N', $idnT), true), "\n";
}
?>
--EXPECT--
Mon 1
Tue 2
Wed 3
Thu 4
Fri 5
Sat 6
Sun 7
