--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod end bound compares to the microsecond
--FILE--
<?php
// A DatePeriod's walk stops at its end date to the microsecond: a date one
// microsecond short of the end is still in, one microsecond past an included
// end is out, and a date exactly on it is in only when the end is included.
$utc = new DateTimeZone('UTC');
$start = new DateTimeImmutable('2021-05-01 10:00:00.500000', $utc);
$day = new DateInterval('P1D');
foreach (['.499999', '.500000', '.500001'] as $us) {
    $end = new DateTimeImmutable("2021-05-03 10:00:00$us", $utc);
    foreach ([0, DatePeriod::INCLUDE_END_DATE] as $opt) {
        $seen = [];
        foreach (new DatePeriod($start, $day, $end, $opt) as $d) {
            $seen[] = $d->format('m-d H:i:s.u');
        }
        echo "end $us", $opt ? ' included' : '', ": ", implode(', ', $seen), "\n";
    }
}
--EXPECT--
end .499999: 05-01 10:00:00.500000, 05-02 10:00:00.500000
end .499999 included: 05-01 10:00:00.500000, 05-02 10:00:00.500000
end .500000: 05-01 10:00:00.500000, 05-02 10:00:00.500000
end .500000 included: 05-01 10:00:00.500000, 05-02 10:00:00.500000, 05-03 10:00:00.500000
end .500001: 05-01 10:00:00.500000, 05-02 10:00:00.500000, 05-03 10:00:00.500000
end .500001 included: 05-01 10:00:00.500000, 05-02 10:00:00.500000, 05-03 10:00:00.500000
