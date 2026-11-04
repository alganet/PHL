--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
add() and sub() treat an interval's hours as elapsed time across DST
--FILE--
<?php
// add() and sub() move a date's wall clock by the interval's years, months and
// days, and then add its hours, minutes and seconds as ELAPSED time -- so an
// hour-based interval across a DST switch keeps its real length, and a time in
// the repeated fall-back hour stays on its side of the switch. A DatePeriod
// still steps every field on the wall clock.
$ny = new DateTimeZone('America/New_York');
$f = 'Y-m-d H:i:s T';
$cases = [
    ['2010-11-06 18:38:28', 'PT7H36M16S'],
    ['2010-11-07 00:10:20', 'PT2H'],
    ['2010-11-07 01:30:00 EDT', 'PT1H'],
    ['2010-11-07 01:14:44 EST', 'PT2M10S'],
    ['2010-03-14 01:30:00', 'PT1H'],
    ['2010-03-13 02:30:00', 'P1D'],
    ['2010-03-13 02:30:00', 'P1DT1H'],
    ['2010-11-06 01:30:00', 'P1DT30M'],
];
foreach ($cases as [$when, $iv]) {
    $d = new DateTimeImmutable($when, $ny);
    $i = new DateInterval($iv);
    echo $d->format($f), " + $iv = ", $d->add($i)->format($f), "\n";
    $e = $d->add($i);
    echo $e->format($f), " - $iv = ", $e->sub($i)->format($f), "\n";
}
$m = new DateTime('2010-11-07 01:14:44 EST');
$m->setTimezone($ny);
date_sub($m, new DateInterval('PT1H2M11S'));
echo "date_sub: ", $m->format($f), "\n";
$inv = new DateInterval('PT2H');
$inv->invert = 1;
echo "inverted: ", (new DateTimeImmutable('2010-11-07 03:00', $ny))->add($inv)->format($f), "\n";
foreach (new DatePeriod(new DateTimeImmutable('2010-11-07 00:30', $ny), new DateInterval('PT1H'), 3) as $p) {
    echo "period: ", $p->format($f), "\n";
}
--EXPECT--
2010-11-06 18:38:28 EDT + PT7H36M16S = 2010-11-07 01:14:44 EST
2010-11-07 01:14:44 EST - PT7H36M16S = 2010-11-06 18:38:28 EDT
2010-11-07 00:10:20 EDT + PT2H = 2010-11-07 01:10:20 EST
2010-11-07 01:10:20 EST - PT2H = 2010-11-07 00:10:20 EDT
2010-11-07 01:30:00 EDT + PT1H = 2010-11-07 02:30:00 EDT
2010-11-07 02:30:00 EDT - PT1H = 2010-11-07 01:30:00 EDT
2010-11-07 01:14:44 EST + PT2M10S = 2010-11-07 01:16:54 EST
2010-11-07 01:16:54 EST - PT2M10S = 2010-11-07 01:14:44 EST
2010-03-14 01:30:00 EST + PT1H = 2010-03-14 03:30:00 EDT
2010-03-14 03:30:00 EDT - PT1H = 2010-03-14 01:30:00 EST
2010-03-13 02:30:00 EST + P1D = 2010-03-14 03:30:00 EDT
2010-03-14 03:30:00 EDT - P1D = 2010-03-13 03:30:00 EST
2010-03-13 02:30:00 EST + P1DT1H = 2010-03-14 04:30:00 EDT
2010-03-14 04:30:00 EDT - P1DT1H = 2010-03-13 03:30:00 EST
2010-11-06 01:30:00 EDT + P1DT30M = 2010-11-07 01:00:00 EST
2010-11-07 01:00:00 EST - P1DT30M = 2010-11-06 00:30:00 EDT
date_sub: 2010-11-07 01:12:33 EDT
inverted: 2010-11-07 01:00:00 EST
period: 2010-11-07 00:30:00 EDT
period: 2010-11-07 01:30:00 EDT
period: 2010-11-07 02:30:00 EST
period: 2010-11-07 03:30:00 EST
