--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An ISO duration takes its designators in order, each once
--FILE--
<?php
// An ISO-8601 duration names its designators in one order -- Y M W D, then T
// and H M S -- each at most once. A week and days add up; a designator out of
// order or given twice makes the whole duration a bad format.
foreach (['P1Y2M3DT4H5M6S', 'P1W2D', 'P2W', 'PT90M', 'P1D1Y', 'P1Y2Y', 'P2D1W', 'P1W1W',
          'PT1S1H', 'PT1M1H', 'P1M1Y', 'P1DT1H1M1S', 'P1Y1M1W1DT1H1M1S'] as $spec) {
    try {
        $i = new DateInterval($spec);
        echo $spec, ': ', $i->format('%y-%m-%d %h:%i:%s'), "\n";
    } catch (Exception $e) {
        echo $spec, ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
foreach (new DatePeriod(new DateTimeImmutable('2020-01-01 00:00', new DateTimeZone('UTC')), new DateInterval('P1W1D'), 2) as $d) {
    echo $d->format('Y-m-d'), "\n";
}
try {
    DatePeriod::createFromISO8601String('R2/2020-01-01T00:00:00Z/P1D1W');
} catch (Exception $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
--EXPECT--
P1Y2M3DT4H5M6S: 1-2-3 4:5:6
P1W2D: 0-0-9 0:0:0
P2W: 0-0-14 0:0:0
PT90M: 0-0-0 0:90:0
P1D1Y: DateMalformedIntervalStringException: Unknown or bad format (P1D1Y)
P1Y2Y: DateMalformedIntervalStringException: Unknown or bad format (P1Y2Y)
P2D1W: DateMalformedIntervalStringException: Unknown or bad format (P2D1W)
P1W1W: DateMalformedIntervalStringException: Unknown or bad format (P1W1W)
PT1S1H: DateMalformedIntervalStringException: Unknown or bad format (PT1S1H)
PT1M1H: DateMalformedIntervalStringException: Unknown or bad format (PT1M1H)
P1M1Y: DateMalformedIntervalStringException: Unknown or bad format (P1M1Y)
P1DT1H1M1S: 0-0-1 1:1:1
P1Y1M1W1DT1H1M1S: 1-1-8 1:1:1
2020-01-01
2020-01-09
2020-01-17
DateMalformedPeriodStringException: Unknown or bad format (R2/2020-01-01T00:00:00Z/P1D1W)
