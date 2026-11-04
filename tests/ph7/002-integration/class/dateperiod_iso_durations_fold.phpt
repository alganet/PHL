--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Several durations in an ISO period string fold into one interval
--FILE--
<?php
// An ISO-8601 period string may carry more than one duration, and each one is
// written into the same interval: days and weeks add to the days already
// there, while years, months, hours, minutes and seconds replace theirs.
foreach ([
    'R2/2012-07-01T00:00:00Z/P1D',
    'R2/2012-07-01T00:00:00Z/P1D/P2D',
    'R2/2012-07-01T00:00:00Z/P1W/P1D',
    'R2/2012-07-01T00:00:00Z/PT12H/PT6H',
    'R2/2012-07-01T00:00:00Z/P1M/P2M/P1D',
    'R2/2012-07-01T00:00:00Z/PT1H/P1D/PT2M',
    'R2/2012-07-01T00:00:00Z/P0001-02-03T04:05:06/P1D',
    'R1 2012-07-01T00:00:00Z P1Y P1D',
] as $spec) {
    $p = DatePeriod::createFromISO8601String($spec);
    $dates = [];
    foreach ($p as $d) {
        $dates[] = $d->format('Y-m-d H:i');
    }
    echo $spec, ': ', $p->getDateInterval()->format('%y %m %d %h:%i:%s'), ' | ', implode(', ', $dates), "\n";
}
--EXPECT--
R2/2012-07-01T00:00:00Z/P1D: 0 0 1 0:0:0 | 2012-07-01 00:00, 2012-07-02 00:00, 2012-07-03 00:00
R2/2012-07-01T00:00:00Z/P1D/P2D: 0 0 3 0:0:0 | 2012-07-01 00:00, 2012-07-04 00:00, 2012-07-07 00:00
R2/2012-07-01T00:00:00Z/P1W/P1D: 0 0 8 0:0:0 | 2012-07-01 00:00, 2012-07-09 00:00, 2012-07-17 00:00
R2/2012-07-01T00:00:00Z/PT12H/PT6H: 0 0 0 6:0:0 | 2012-07-01 00:00, 2012-07-01 06:00, 2012-07-01 12:00
R2/2012-07-01T00:00:00Z/P1M/P2M/P1D: 0 2 1 0:0:0 | 2012-07-01 00:00, 2012-09-02 00:00, 2012-11-03 00:00
R2/2012-07-01T00:00:00Z/PT1H/P1D/PT2M: 0 0 1 1:2:0 | 2012-07-01 00:00, 2012-07-02 01:02, 2012-07-03 02:04
R2/2012-07-01T00:00:00Z/P0001-02-03T04:05:06/P1D: 1 2 4 4:5:6 | 2012-07-01 00:00, 2013-09-05 04:05, 2014-11-09 08:10
R1 2012-07-01T00:00:00Z P1Y P1D: 1 0 1 0:0:0 | 2012-07-01 00:00, 2013-07-02 00:00
