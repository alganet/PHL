--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
setDate() into an hour a DST switch skipped keeps the wall clock it was given
--DESCRIPTION--
php keeps a date's civil fields as the truth and derives the instant from them.
setDate() and setISODate() write the fields and do not read them back, so a
date set into the hour New York skips keeps 02:30 -- shown as `02:30 EDT`, the
instant being 03:30's -- and every door that starts from the fields (format,
the date property, a second setDate(), modify(), the date part of add()/sub(),
a period, diff(), the copies) starts from 02:30: the next day is 02:30, not
03:30. Here the date was the instant alone, so all of them read 03:30. A door
that writes the instant or the offset reads the fields back.
--FILE--
<?php
date_default_timezone_set('America/New_York');
/* 2026-03-08 02:00 to 03:00 does not exist in New York */
function held() { $d = new DateTime('2026-03-01 02:30:00'); $d->setDate(2026, 3, 8); return $d; }

$d = held();
echo $d->format('c T U'), "\n";               // the fields kept; the instant is 03:30's
var_dump($d->getTimestamp() === (new DateTime('2026-03-08 03:30:00'))->getTimestamp());
echo json_encode($d), "\n";
echo (clone $d)->format('c'), "\n";
echo DateTimeImmutable::createFromMutable($d)->format('c'), "\n";

/* the doors that start from the fields */
$d = held(); $d->setDate(2026, 3, 9); echo "setDate again ", $d->format('c'), "\n";
$d = held(); $d->modify('+1 day'); echo "modify +1 day ", $d->format('c'), "\n";
$d = held(); $d->add(new DateInterval('P1D')); echo "add P1D ", $d->format('c'), "\n";
$d = held(); $d->sub(new DateInterval('P1D')); echo "sub P1D ", $d->format('c'), "\n";
echo "diff ", (new DateTime('2026-03-08 05:00'))->diff(held())->format('%R%h:%I'), "\n";
foreach (new DatePeriod(held(), new DateInterval('P1D'), 1) as $x) { echo "period ", $x->format('c'), "\n"; }
$d = new DateTime('2026-03-01 02:30:00'); $d->setISODate(2026, 10, 7); echo "setISODate ", $d->format('c'), "\n";
echo "date_date_set ", date_format(date_date_set(date_create('2026-03-01 02:30'), 2026, 3, 8), 'c'), "\n";

/* ...and the ones that read the fields back from the instant */
$d = held(); $d->modify('+0 days'); echo "modify +0 days ", $d->format('c'), "\n";
$d = held(); $d->add(new DateInterval('PT1H')); echo "add PT1H ", $d->format('c'), "\n";
$d = held(); $d->setTime(2, 45); echo "setTime ", $d->format('c'), "\n";
$d = held(); $d->setTimestamp($d->getTimestamp()); echo "setTimestamp ", $d->format('c'), "\n";
$d = held(); $d->setTimezone(new DateTimeZone('UTC')); echo "setTimezone ", $d->format('c'), "\n";
echo "unserialize ", unserialize(serialize(held()))->format('c'), "\n";
$d = new DateTime('2026-03-08 01:59:59'); $d->setDate(2026, 3, 8); echo "no gap ", $d->format('c'), "\n";
--EXPECT--
2026-03-08T02:30:00-04:00 EDT 1772955000
bool(true)
{"date":"2026-03-08 02:30:00.000000","timezone_type":3,"timezone":"America\/New_York"}
2026-03-08T02:30:00-04:00
2026-03-08T02:30:00-04:00
setDate again 2026-03-09T02:30:00-04:00
modify +1 day 2026-03-09T02:30:00-04:00
add P1D 2026-03-09T02:30:00-04:00
sub P1D 2026-03-07T02:30:00-05:00
diff -2:30
period 2026-03-08T02:30:00-04:00
period 2026-03-09T02:30:00-04:00
setISODate 2026-03-08T02:30:00-04:00
date_date_set 2026-03-08T02:30:00-04:00
modify +0 days 2026-03-08T03:30:00-04:00
add PT1H 2026-03-08T04:30:00-04:00
setTime 2026-03-08T03:45:00-04:00
setTimestamp 2026-03-08T03:30:00-04:00
setTimezone 2026-03-08T07:30:00+00:00
unserialize 2026-03-08T03:30:00-04:00
no gap 2026-03-08T01:59:59-05:00
