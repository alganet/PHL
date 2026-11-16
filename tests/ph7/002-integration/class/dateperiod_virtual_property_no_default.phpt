--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod's virtual properties report no default value
--FILE--
<?php
// DatePeriod's seven properties are virtual in php: no slot, so no default,
// whatever the object answers once constructed.
foreach (['start', 'current', 'end', 'interval', 'recurrences', 'include_start_date', 'include_end_date'] as $n) {
    $p = new ReflectionProperty('DatePeriod', $n);
    echo $n, ': ', var_export($p->hasDefaultValue(), true), ' ', $p;
}
var_dump((new ReflectionClass('DatePeriod'))->getDefaultProperties());
var_dump(get_class_vars('DatePeriod'));
set_error_handler(function ($no, $msg) { echo "E$no: $msg\n"; return true; });
var_dump((new ReflectionProperty('DatePeriod', 'recurrences'))->getDefaultValue());
restore_error_handler();
// the objects themselves still answer
$d = new DatePeriod(new DateTimeImmutable('2020-01-01'), new DateInterval('P1D'), 2);
var_dump($d->recurrences, $d->include_start_date, $d->start->format('Y-m-d'));
--EXPECT--
start: false Property [ public virtual ?DateTimeInterface $start ]
current: false Property [ public virtual ?DateTimeInterface $current ]
end: false Property [ public virtual ?DateTimeInterface $end ]
interval: false Property [ public virtual ?DateInterval $interval ]
recurrences: false Property [ public virtual int $recurrences ]
include_start_date: false Property [ public virtual bool $include_start_date ]
include_end_date: false Property [ public virtual bool $include_end_date ]
array(0) {
}
array(0) {
}
E8192: ReflectionProperty::getDefaultValue() for a property without a default value is deprecated, use ReflectionProperty::hasDefaultValue() to check if the default value exists
NULL
int(3)
bool(true)
string(10) "2020-01-01"
