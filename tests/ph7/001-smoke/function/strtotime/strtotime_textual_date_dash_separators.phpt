--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtotime() reads a textual-month date with dashes between its fields, as php does
--FILE--
<?php
/* php's textual dates take the dash among their separators, in either order:
 * day-month-year, day-month, month-day and month-year. That includes php's
 * own oddity: in `15 January -1 day` the -1 is the YEAR, and `day` is then no
 * zone at all. */
date_default_timezone_set('UTC');
foreach (['29-Feb-2024', '29-February-2024', '29 - Feb - 2024', '29-Feb', '29th-Feb-2024', '29-Feb.2024', '00-Feb-29', '3-Feb-29',
          'Feb-29', 'January-15', '15-January', 'Feb-2024', '29-feb-2024 10:00', '15 January -1 day', 'Jan 15 -1 day'] as $tdS) {
    echo str_pad(json_encode($tdS), 22), var_export(strtotime($tdS, 1700000000), true), "\n";
}
?>
--EXPECT--
"29-Feb-2024"         1709164800
"29-February-2024"    1709164800
"29 - Feb - 2024"     1709164800
"29-Feb"              1677628800
"29th-Feb-2024"       1709164800
"29-Feb.2024"         1709164800
"00-Feb-29"           1864512000
"3-Feb-29"            1864771200
"Feb-29"              1677628800
"January-15"          1673740800
"15-January"          1673740800
"Feb-2024"            1706745600
"29-feb-2024 10:00"   1709200800
"15 January -1 day"   false
"Jan 15 -1 day"       1673654400
