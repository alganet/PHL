--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod restore refuses a shape no period could hold
--FILE--
<?php
// DatePeriod::__set_state() and __unserialize() take back only what a real
// period could hold: an end or a current needs a start, the interval must be a
// constructed DateInterval of that very class, the recurrence count must fit a
// C int and not be negative, and a date nobody constructed is refused.
class MyInterval extends DateInterval {}
$start = new DateTimeImmutable('2024-03-01 00:00', new DateTimeZone('UTC'));
$end = new DateTimeImmutable('2024-03-05 00:00', new DateTimeZone('UTC'));
$iv = new DateInterval('P1D');
$base = ['start' => $start, 'current' => null, 'end' => $end, 'interval' => $iv,
         'recurrences' => 1, 'include_start_date' => true, 'include_end_date' => false];
$blank = (new ReflectionClass('DateTimeImmutable'))->newInstanceWithoutConstructor();
$blankIv = (new ReflectionClass('DateInterval'))->newInstanceWithoutConstructor();
$cases = [
    'whole' => [],
    'no start, no end' => ['start' => null, 'end' => null],
    'no start, an end' => ['start' => null],
    'no start, a current' => ['start' => null, 'end' => null, 'current' => $start],
    'null interval' => ['interval' => null],
    'interval subclass' => ['interval' => new MyInterval('P1D')],
    'unbuilt interval' => ['interval' => $blankIv],
    'unbuilt start' => ['start' => $blank],
    'recurrences -1' => ['recurrences' => -1],
    'recurrences 0' => ['recurrences' => 0],
    'recurrences 2**31' => ['recurrences' => 2147483648],
    'recurrences 2**31-1' => ['recurrences' => 2147483647],
];
foreach ($cases as $name => $over) {
    $data = array_merge($base, $over);
    try {
        $p = DatePeriod::__set_state($data);
        echo "set_state $name: ok, recurrences ", var_export($p->recurrences, true), "\n";
    } catch (Error $e) {
        echo "set_state $name: ", $e->getMessage(), "\n";
    }
    try {
        $p = (new ReflectionClass('DatePeriod'))->newInstanceWithoutConstructor();
        $p->__unserialize($data);
        echo "unserialize $name: ok\n";
    } catch (Error $e) {
        echo "unserialize $name: ", $e->getMessage(), "\n";
    }
}
--EXPECT--
set_state whole: ok, recurrences 1
unserialize whole: ok
set_state no start, no end: ok, recurrences 1
unserialize no start, no end: ok
set_state no start, an end: Invalid serialization data for DatePeriod object
unserialize no start, an end: Invalid serialization data for DatePeriod object
set_state no start, a current: Invalid serialization data for DatePeriod object
unserialize no start, a current: Invalid serialization data for DatePeriod object
set_state null interval: Invalid serialization data for DatePeriod object
unserialize null interval: Invalid serialization data for DatePeriod object
set_state interval subclass: Invalid serialization data for DatePeriod object
unserialize interval subclass: Invalid serialization data for DatePeriod object
set_state unbuilt interval: Invalid serialization data for DatePeriod object
unserialize unbuilt interval: Invalid serialization data for DatePeriod object
set_state unbuilt start: Invalid serialization data for DatePeriod object
unserialize unbuilt start: Invalid serialization data for DatePeriod object
set_state recurrences -1: Invalid serialization data for DatePeriod object
unserialize recurrences -1: Invalid serialization data for DatePeriod object
set_state recurrences 0: ok, recurrences 0
unserialize recurrences 0: ok
set_state recurrences 2**31: Invalid serialization data for DatePeriod object
unserialize recurrences 2**31: Invalid serialization data for DatePeriod object
set_state recurrences 2**31-1: ok, recurrences 2147483647
unserialize recurrences 2**31-1: ok
