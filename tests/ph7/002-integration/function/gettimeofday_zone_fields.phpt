--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
gettimeofday() answers minuteswest and dsttime for the default timezone too
--FILE--
<?php
/* php's array is sec, usec, minuteswest (the offset in minutes WEST of
 * UTC) and dsttime. Zones without daylight time keep this date-independent. */
foreach (['UTC', 'Asia/Kolkata', 'Asia/Tokyo', 'America/Bogota'] as $zone) {
    date_default_timezone_set($zone);
    $g = gettimeofday();
    echo $zone, ": ", json_encode(array_keys($g)), " ", $g['minuteswest'], " ", $g['dsttime'], "\n";
}
var_dump(is_float(gettimeofday(true)));
--EXPECT--
UTC: ["sec","usec","minuteswest","dsttime"] 0 0
Asia/Kolkata: ["sec","usec","minuteswest","dsttime"] -330 0
Asia/Tokyo: ["sec","usec","minuteswest","dsttime"] -540 0
America/Bogota: ["sec","usec","minuteswest","dsttime"] 300 0
bool(true)
