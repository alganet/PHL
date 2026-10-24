--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtotime() reads php's Mon-DD-YY and YY-Mon-DD dates, the month abbreviated between two dashes
--FILE--
<?php
/* php's two dash spellings with a month ABBREVIATION in the middle:
 * Mon-DD-Y[YYY] and Y[YYY]-Mon-DD. The day is exactly two digits, 00 to 31,
 * and a leading number that could be a day belongs to day-month-year instead
 * (24-Feb-29 is 2029-02-24, 32-Feb-29 is 2032-02-29). A one- or two-digit year
 * takes php's century window; a three-digit one stays as written. */
date_default_timezone_set('UTC');
foreach (['May-09-78', 'Dec-22-78', 'dec-22-1978', 'Sept-09-78', 'Feb-29-2024', 'Jan-15-2024', 'Feb-29-123', 'jan-00-2000', 'sep-9-78', 'February-29-2024',
          '78-Dec-22', '2024-Feb-29', '1999-Jan-01', '99-Jan-01', '32-Feb-29', '24-Feb-29', '2024-feb-00', '2024-feb-9', '2024-Feb-29x', 'May-09-78 10:00', '2024-Feb-29 10:00'] as $pgS) {
    $pgP = date_parse($pgS);
    echo str_pad(json_encode($pgS), 22), var_export(strtotime($pgS, 1700000000), true), ' ', json_encode([$pgP['year'], $pgP['month'], $pgP['day'], $pgP['warning_count'], $pgP['error_count']]), "\n";
}
?>
--EXPECT--
"May-09-78"           263520000 [1978,5,9,0,0]
"Dec-22-78"           283132800 [1978,12,22,0,0]
"dec-22-1978"         283132800 [1978,12,22,0,0]
"Sept-09-78"          274147200 [1978,9,9,0,0]
"Feb-29-2024"         1709164800 [2024,2,29,0,0]
"Jan-15-2024"         1705276800 [2024,1,15,0,0]
"Feb-29-123"          -58280601600 [123,2,29,1,0]
"jan-00-2000"         946598400 [2000,1,0,1,0]
"sep-9-78"            1694682000 [false,9,false,2,0]
"February-29-2024"    1676437200 [false,2,false,2,0]
"78-Dec-22"           283132800 [1978,12,22,0,0]
"2024-Feb-29"         1709164800 [2024,2,29,0,0]
"1999-Jan-01"         915148800 [1999,1,1,0,0]
"99-Jan-01"           915148800 [1999,1,1,0,0]
"32-Feb-29"           1961625600 [2032,2,29,0,0]
"24-Feb-29"           1866585600 [2029,2,24,0,0]
"2024-feb-00"         1706659200 [2024,2,0,1,0]
"2024-feb-9"          1706778000 [2024,2,1,0,0]
"2024-Feb-29x"        1709204400 [2024,2,29,0,0]
"May-09-78 10:00"     263556000 [1978,5,9,0,0]
"2024-Feb-29 10:00"   1709200800 [2024,2,29,0,0]
