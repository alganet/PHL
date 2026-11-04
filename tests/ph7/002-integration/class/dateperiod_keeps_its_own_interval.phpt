--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod keeps its own copy of the interval
--FILE--
<?php
// A DatePeriod keeps its own copy of the interval it was built with, and
// getDateInterval() hands out a new DateInterval each call: changing the one
// passed in, or the one handed out, does not move the period. The copy is a
// plain DateInterval whatever subclass came in, and a from-string interval's
// copy shows its parsed fields while still landing on the weekday its words
// name.
class Span extends DateInterval {}
$utc = new DateTimeZone('UTC');
$start = new DateTimeImmutable('2024-01-10 08:30', $utc);

$iv = new Span('P1D');
$p = new DatePeriod($start, $iv, 2);
$iv->d = 9;
$out = $p->getDateInterval();
$out->d = 5;
echo get_class($p->getDateInterval()), " d=", $p->getDateInterval()->d, "\n";
var_dump($p->getDateInterval() === $p->getDateInterval());
foreach ($p as $d) echo $d->format('D Y-m-d H:i'), "\n";

$p = new DatePeriod($start, DateInterval::createFromDateString('first monday of next month'), 2);
$g = $p->getDateInterval();
echo "m=", $g->m, " d=", $g->d, "\n";
var_dump(get_object_vars($g)['from_string']);
foreach ($p as $d) echo $d->format('D Y-m-d H:i'), "\n";
echo $start->add($g)->format('D Y-m-d H:i'), "\n";
echo serialize($g), "\n";

$diff = $start->diff(new DateTimeImmutable('2024-02-11 08:30', $utc));
var_dump((new DatePeriod($start, $diff, 1))->getDateInterval()->days);
--EXPECT--
DateInterval d=1
bool(false)
Wed 2024-01-10 08:30
Thu 2024-01-11 08:30
Fri 2024-01-12 08:30
m=1 d=0
bool(false)
Wed 2024-01-10 08:30
Mon 2024-02-05 08:30
Mon 2024-03-04 08:30
Mon 2024-02-05 08:30
O:12:"DateInterval":10:{s:1:"y";i:0;s:1:"m";i:1;s:1:"d";i:0;s:1:"h";i:0;s:1:"i";i:0;s:1:"s";i:0;s:1:"f";d:0;s:6:"invert";i:0;s:4:"days";b:0;s:11:"from_string";b:0;}
int(32)
