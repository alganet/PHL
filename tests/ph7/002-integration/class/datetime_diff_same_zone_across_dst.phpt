--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
diff() in one identifier zone corrects for a DST switch
--FILE--
<?php
// diff() between two dates of the same identifier zone takes the two wall
// clocks' difference, ordered by wall clock, and corrects it by the offset
// change when the pair straddles a DST switch -- so across a fall-back night
// the answer is the elapsed time, and a pair inside the repeated hour is told
// apart by its offsets.
$ny = new DateTimeZone('America/New_York');
$f = 'Y-m-d H:i:s T';
$pairs = [
    ['2010-11-06 18:38:28', '2010-11-07 01:14:44 EST'],
    ['2010-11-07 00:10:20', '2010-11-07 03:16:55'],
    ['2010-11-07 01:12:33 EDT', '2010-11-07 01:14:44 EST'],
    ['2010-11-07 01:59:59 EDT', '2010-11-07 01:00:00 EST'],
    ['2010-03-13 18:38:28', '2010-03-14 03:16:55'],
    ['2010-03-14 01:59:59', '2010-03-14 03:00:00'],
    ['2010-03-13 03:00:00', '2010-03-14 03:00:00'],
    ['2010-01-01 00:00:00', '2010-08-01 00:00:00'],
    ['2010-11-06 01:30:00', '2010-11-07 01:30:00 EST'],
];
foreach ($pairs as [$a, $b]) {
    // (a string naming EDT or EST is read in that abbreviation; setTimezone()
    // moves the same instant onto the identifier zone)
    $x = (new DateTimeImmutable($a, $ny))->setTimezone($ny);
    $y = (new DateTimeImmutable($b, $ny))->setTimezone($ny);
    foreach ([[$x, $y], [$y, $x]] as [$p, $q]) {
        echo $p->format($f), ' -> ', $q->format($f), ': ',
            $p->diff($q)->format('%R %yy %mm %dd %hh %im %ss days=%a'), "\n";
    }
}
--EXPECT--
2010-11-06 18:38:28 EDT -> 2010-11-07 01:14:44 EST: + 0y 0m 0d 7h 36m 16s days=0
2010-11-07 01:14:44 EST -> 2010-11-06 18:38:28 EDT: - 0y 0m 0d 7h 36m 16s days=0
2010-11-07 00:10:20 EDT -> 2010-11-07 03:16:55 EST: + 0y 0m 0d 4h 6m 35s days=0
2010-11-07 03:16:55 EST -> 2010-11-07 00:10:20 EDT: - 0y 0m 0d 4h 6m 35s days=0
2010-11-07 01:12:33 EDT -> 2010-11-07 01:14:44 EST: + 0y 0m 0d 1h 2m 11s days=0
2010-11-07 01:14:44 EST -> 2010-11-07 01:12:33 EDT: - 0y 0m 0d 1h 2m 11s days=0
2010-11-07 01:59:59 EDT -> 2010-11-07 01:00:00 EST: + 0y 0m 0d 0h 0m 1s days=0
2010-11-07 01:00:00 EST -> 2010-11-07 01:59:59 EDT: - 0y 0m 0d 0h 0m 1s days=0
2010-03-13 18:38:28 EST -> 2010-03-14 03:16:55 EDT: + 0y 0m 0d 7h 38m 27s days=0
2010-03-14 03:16:55 EDT -> 2010-03-13 18:38:28 EST: - 0y 0m 0d 7h 38m 27s days=0
2010-03-14 01:59:59 EST -> 2010-03-14 03:00:00 EDT: + 0y 0m 0d 0h 0m 1s days=0
2010-03-14 03:00:00 EDT -> 2010-03-14 01:59:59 EST: - 0y 0m 0d 0h 0m 1s days=0
2010-03-13 03:00:00 EST -> 2010-03-14 03:00:00 EDT: + 0y 0m 1d 0h 0m 0s days=1
2010-03-14 03:00:00 EDT -> 2010-03-13 03:00:00 EST: - 0y 0m 1d 0h 0m 0s days=1
2010-01-01 00:00:00 EST -> 2010-08-01 00:00:00 EDT: + 0y 7m 0d 0h 0m 0s days=212
2010-08-01 00:00:00 EDT -> 2010-01-01 00:00:00 EST: - 0y 7m 0d 0h 0m 0s days=212
2010-11-06 01:30:00 EDT -> 2010-11-07 01:30:00 EST: + 0y 0m 1d 0h 0m 0s days=1
2010-11-07 01:30:00 EST -> 2010-11-06 01:30:00 EDT: - 0y 0m 1d 0h 0m 0s days=1
