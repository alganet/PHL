--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DatePeriod walk keeps its own cursor: changing a yielded date does not move it
--FILE--
<?php
/* php hands out a new date object at every step, so a loop that modify()s
 * the date it was given leaves the walk (and the period's `current`) alone. */
date_default_timezone_set('UTC');
$p = new DatePeriod(new DateTime('2008-01-01'),
    DateInterval::createFromDateString('first day of next month'), new DateTime('2008-06-30'));
foreach ($p as $dt) {
    echo $dt->modify('3 tuesday')->format('l Y-m-d'), "\n";
}
$p = new DatePeriod(new DateTime('2020-01-01'), new DateInterval('P1D'), 2);
$seen = [];
foreach ($p as $k => $dt) {
    $seen[] = $dt;
    $dt->modify('+1 year');
}
echo implode(' ', array_map(fn($d) => $d->format('Y-m-d'), $seen)), "\n";
var_dump($seen[0] !== $seen[1], $p->current->format('Y-m-d'));
--EXPECT--
Tuesday 2008-01-15
Tuesday 2008-02-19
Tuesday 2008-03-18
Tuesday 2008-04-15
Tuesday 2008-05-20
Tuesday 2008-06-17
2021-01-01 2021-01-02 2021-01-03
bool(true)
string(10) "2020-01-04"
