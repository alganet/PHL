--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod's ISO string is scanned in parts, and its counts include the bounds
--FILE--
<?php
/* php reads `/`-separated parts in any order: R<n>, a duration, and UTC dates
 * (YYYY-MM-DDTHH:MM:SSZ or YYYYMMDDTHHMMSSZ) -- the first the start, one after
 * a date or the duration the end -- then names what is missing in a fixed
 * order. A trailing Z is the offset +00:00. The `recurrences` property counts
 * the included start and end with the recurrences. */
date_default_timezone_set('UTC');
$specs = [
    "R4/2012-07-01T00:00:00Z/P7D", "R2/20120701T000000Z/P1D", "R4//2012-07-01T00:00:00Z/P7D",
    "2012-07-01T00:00:00Z/P7D/2012-07-20T00:00:00Z", "R2/2012-07-01T00:00:00Z/P1D/2012-07-02T00:00:00Z",
    "R4/2012-07-01T00:00:00Z", "R4/P7D", "R4/P7D/2012-07-01T00:00:00Z", "2012-07-01T00:00:00Z/P7D",
    "R1/2012-07-01T00:00:00+02:00/P1D", "R2/2012-07-01/P1D", "R/2012-07-01T00:00:00Z/P7D", "R0/2012-07-01T00:00:00Z/P7D",
];
foreach ($specs as $spec) {
    try {
        $p = DatePeriod::createFromISO8601String($spec);
        $dates = [];
        foreach ($p as $d) { $dates[] = $d->format('m-d P'); }
        echo "$spec: ", implode(",", $dates), " ", json_encode([$p->getRecurrences(), $p->recurrences, $p->start->getTimezone()->getName()]), "\n";
    } catch (Exception $e) {
        echo "$spec: ", $e->getMessage(), "\n";
    }
}
$s = new DateTime('2018-12-31'); $i = new DateInterval('P1M');
foreach ([0, DatePeriod::EXCLUDE_START_DATE, DatePeriod::INCLUDE_END_DATE] as $opt) {
    $p = new DatePeriod($s, $i, 5, $opt);
    echo $opt, ": ", json_encode([$p->getRecurrences(), $p->recurrences, iterator_count($p)]), "\n";
    $p = new DatePeriod($s, $i, new DateTime('2019-03-31'), $opt);
    echo $opt, " end: ", json_encode([$p->getRecurrences(), $p->recurrences, iterator_count($p)]), "\n";
}
--EXPECT--
R4/2012-07-01T00:00:00Z/P7D: 07-01 +00:00,07-08 +00:00,07-15 +00:00,07-22 +00:00,07-29 +00:00 [4,5,"+00:00"]
R2/20120701T000000Z/P1D: 07-01 +00:00,07-02 +00:00,07-03 +00:00 [2,3,"+00:00"]
R4//2012-07-01T00:00:00Z/P7D: 07-01 +00:00,07-08 +00:00,07-15 +00:00,07-22 +00:00,07-29 +00:00 [4,5,"+00:00"]
2012-07-01T00:00:00Z/P7D/2012-07-20T00:00:00Z: 07-01 +00:00,07-08 +00:00,07-15 +00:00 [null,1,"+00:00"]
R2/2012-07-01T00:00:00Z/P1D/2012-07-02T00:00:00Z: 07-01 +00:00 [2,3,"+00:00"]
R4/2012-07-01T00:00:00Z: DatePeriod::createFromISO8601String(): ISO interval must contain an interval, "R4/2012-07-01T00:00:00Z" given
R4/P7D: DatePeriod::createFromISO8601String(): ISO interval must contain a start date, "R4/P7D" given
R4/P7D/2012-07-01T00:00:00Z: DatePeriod::createFromISO8601String(): ISO interval must contain a start date, "R4/P7D/2012-07-01T00:00:00Z" given
2012-07-01T00:00:00Z/P7D: DatePeriod::createFromISO8601String(): ISO interval must contain an end date or a recurrence count, "2012-07-01T00:00:00Z/P7D" given
R1/2012-07-01T00:00:00+02:00/P1D: Unknown or bad format (R1/2012-07-01T00:00:00+02:00/P1D)
R2/2012-07-01/P1D: Unknown or bad format (R2/2012-07-01/P1D)
R/2012-07-01T00:00:00Z/P7D: Unknown or bad format (R/2012-07-01T00:00:00Z/P7D)
R0/2012-07-01T00:00:00Z/P7D: DatePeriod::createFromISO8601String(): ISO interval must contain an end date or a recurrence count, "R0/2012-07-01T00:00:00Z/P7D" given
0: [5,6,6]
0 end: [null,1,3]
1: [5,5,5]
1 end: [null,0,2]
2: [5,7,7]
2 end: [null,2,3]
