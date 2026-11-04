--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateTime's setDate() and setTime() carry out-of-range parts through the calendar
--FILE--
<?php
/* php carries the month into the year first, then walks the day through
 * the calendar from that month, and the clock into the days; the parts are
 * whole ints, so a value past 32 bits lands far away rather than wrapping. */
$utc = new DateTimeZone('UTC');
$dates = [[2020, 13, 1], [2020, 0, 1], [2020, 25, -40], [2020, 100000, 1], [2020, 1, 400],
    [2020, 4294967297, 1], [2020, 1, 4294967297]];
foreach ($dates as $d) {
    echo "setDate", json_encode($d), " ", (new DateTime('2020-01-01 10:00:00', $utc))->setDate(...$d)->format('Y-m-d H:i:s'), "\n";
}
$times = [[25, 0], [0, -1], [-30, 0, 0], [0, 0, 100000], [4294967297, 0], [0, 0, 4294967297]];
foreach ($times as $t) {
    echo "setTime", json_encode($t), " ", (new DateTime('2020-01-01 10:00:00', $utc))->setTime(...$t)->format('Y-m-d H:i:s'), "\n";
}
echo date_date_set(new DateTime('2020-01-01 10:00:00', $utc), 2020, 25, -40)->format('Y-m-d'), "\n";
echo date_time_set(new DateTime('2020-01-01 10:00:00', $utc), 0, 4294967297)->format('Y-m-d H:i:s'), "\n";
--EXPECT--
setDate[2020,13,1] 2021-01-01 10:00:00
setDate[2020,0,1] 2019-12-01 10:00:00
setDate[2020,25,-40] 2021-11-21 10:00:00
setDate[2020,100000,1] 10353-04-01 10:00:00
setDate[2020,1,400] 2021-02-03 10:00:00
setDate[2020,4294967297,1] 357915961-05-01 10:00:00
setDate[2020,1,4294967297] 11761241-01-20 10:00:00
setTime[25,0] 2020-01-02 01:00:00
setTime[0,-1] 2019-12-31 23:59:00
setTime[-30,0,0] 2019-12-30 18:00:00
setTime[0,0,100000] 2020-01-02 03:46:40
setTime[4294967297,0] 491987-07-18 17:00:00
setTime[0,0,4294967297] 2156-02-07 06:28:17
2021-11-21
10186-02-15 04:17:00
