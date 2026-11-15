--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A setter, modify() or add() on a repeated hour takes the side the object's daylight flag points to
--FILE--
<?php
// php re-solves the wall clock of an object that already holds a date with
// that object's current daylight flag as an input: across a fall-back night
// the same 01:30 is the daylight or the standard instant depending on where
// the object came from (and on which side of UTC the zone lies).
date_default_timezone_set('UTC');
$cases = [
    ['America/New_York', 2023, 11, 5, 1, 30],
    ['Australia/Lord_Howe', 2021, 4, 4, 1, 45],
    ['Europe/Berlin', 2024, 10, 27, 2, 30],
    ['Pacific/Chatham', 2024, 4, 7, 2, 50],
    ['America/New_York', 2024, 3, 10, 2, 30],   // a skipped hour
];
foreach ($cases as [$z, $y, $m, $d, $h, $i]) {
    $tz = new DateTimeZone($z);
    echo "== $z ", sprintf('%04d-%02d-%02d %02d:%02d', $y, $m, $d, $h, $i), "\n";
    foreach (['2024-01-15 12:00', '2024-07-01 12:00', sprintf('%04d-%02d-%02d 00:10', $y, $m, $d), sprintf('%04d-%02d-%02d 06:00', $y, $m, $d)] as $from) {
        $o = new DateTime($from, $tz);
        $w = sprintf('%04d-%02d-%02d %02d:%02d', $y, $m, $d, $h, $i);
        echo str_pad($from, 17), ' dst=', $o->format('I'), ': ',
            (clone $o)->setDate($y, $m, $d)->setTime($h, $i)->format('H:i T'), ' | ',
            // (read back through the instant: php's setDate() keeps the fields it
            // was given, so into a skipped hour it shows a time that day lacks)
            (new DateTime('@' . (clone $o)->setTime($h, $i)->setDate($y, $m, $d)->getTimestamp()))->setTimezone($tz)->format('H:i T'), ' | ',
            DateTimeImmutable::createFromMutable($o)->setDate($y, $m, $d)->setTime($h, $i)->format('H:i T'), ' | ',
            (clone $o)->setISODate((int)date('o', mktime(12, 0, 0, $m, $d, $y)), (int)date('W', mktime(12, 0, 0, $m, $d, $y)), (int)date('N', mktime(12, 0, 0, $m, $d, $y)))->setTime($h, $i)->format('H:i T'), ' | ',
            (clone $o)->modify($w)->format('H:i T'), ' | ',
            (clone $o)->setDate($y, $m, $d)->setTime($h, $i)->add(new DateInterval('P1D'))->sub(new DateInterval('P1D'))->format('H:i T'), "\n";
    }
}
?>
--EXPECT--
== America/New_York 2023-11-05 01:30
2024-01-15 12:00  dst=0: 01:30 EST | 01:30 EST | 01:30 EST | 01:30 EST | 01:30 EST | 01:30 EST
2024-07-01 12:00  dst=1: 01:30 EST | 01:30 EDT | 01:30 EST | 01:30 EST | 01:30 EDT | 01:30 EST
2023-11-05 00:10  dst=1: 01:30 EDT | 01:30 EDT | 01:30 EDT | 01:30 EDT | 01:30 EDT | 01:30 EST
2023-11-05 06:00  dst=0: 01:30 EST | 01:30 EST | 01:30 EST | 01:30 EST | 01:30 EST | 01:30 EST
== Australia/Lord_Howe 2021-04-04 01:45
2024-01-15 12:00  dst=1: 01:45 +1030 | 01:45 +11 | 01:45 +1030 | 01:45 +1030 | 01:45 +11 | 01:45 +1030
2024-07-01 12:00  dst=0: 01:45 +1030 | 01:45 +1030 | 01:45 +1030 | 01:45 +1030 | 01:45 +1030 | 01:45 +1030
2021-04-04 00:10  dst=1: 01:45 +11 | 01:45 +11 | 01:45 +11 | 01:45 +11 | 01:45 +11 | 01:45 +1030
2021-04-04 06:00  dst=0: 01:45 +1030 | 01:45 +1030 | 01:45 +1030 | 01:45 +1030 | 01:45 +1030 | 01:45 +1030
== Europe/Berlin 2024-10-27 02:30
2024-01-15 12:00  dst=0: 02:30 CET | 02:30 CET | 02:30 CET | 02:30 CET | 02:30 CET | 02:30 CET
2024-07-01 12:00  dst=1: 02:30 CET | 02:30 CEST | 02:30 CET | 02:30 CET | 02:30 CEST | 02:30 CET
2024-10-27 00:10  dst=1: 02:30 CEST | 02:30 CEST | 02:30 CEST | 02:30 CEST | 02:30 CEST | 02:30 CET
2024-10-27 06:00  dst=0: 02:30 CET | 02:30 CET | 02:30 CET | 02:30 CET | 02:30 CET | 02:30 CET
== Pacific/Chatham 2024-04-07 02:50
2024-01-15 12:00  dst=1: 02:50 +1245 | 02:50 +1345 | 02:50 +1245 | 02:50 +1245 | 02:50 +1345 | 02:50 +1245
2024-07-01 12:00  dst=0: 02:50 +1245 | 02:50 +1245 | 02:50 +1245 | 02:50 +1245 | 02:50 +1245 | 02:50 +1245
2024-04-07 00:10  dst=1: 02:50 +1345 | 02:50 +1345 | 02:50 +1345 | 02:50 +1345 | 02:50 +1345 | 02:50 +1245
2024-04-07 06:00  dst=0: 02:50 +1245 | 02:50 +1245 | 02:50 +1245 | 02:50 +1245 | 02:50 +1245 | 02:50 +1245
== America/New_York 2024-03-10 02:30
2024-01-15 12:00  dst=0: 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT
2024-07-01 12:00  dst=1: 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT
2024-03-10 00:10  dst=0: 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT
2024-03-10 06:00  dst=1: 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT | 03:30 EDT
