--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The date classes list their methods in php's declaration order, which differs between DateTime and DateTimeImmutable
--FILE--
<?php
foreach (array('DateTimeInterface', 'DateTime', 'DateTimeImmutable', 'DateTimeZone', 'DateInterval', 'DatePeriod') as $class) {
    echo $class, ': ', implode(' ', get_class_methods($class)), "\n";
    $names = array();
    foreach ((new ReflectionClass($class))->getMethods() as $m) {
        $names[] = $m->name;
    }
    echo '  reflection agrees: ', var_export($names === get_class_methods($class), true), "\n";
}
--EXPECT--
DateTimeInterface: format getTimezone getOffset getTimestamp getMicrosecond diff __wakeup __serialize __unserialize
  reflection agrees: true
DateTime: __construct __serialize __unserialize __wakeup __set_state createFromImmutable createFromInterface createFromFormat createFromTimestamp getLastErrors format modify add sub getTimezone setTimezone getOffset getMicrosecond setTime setDate setISODate setTimestamp setMicrosecond getTimestamp diff
  reflection agrees: true
DateTimeImmutable: __construct __serialize __unserialize __wakeup __set_state createFromFormat createFromTimestamp getLastErrors format getTimezone getOffset getTimestamp getMicrosecond diff modify add sub setTimezone setTime setDate setISODate setTimestamp setMicrosecond createFromMutable createFromInterface
  reflection agrees: true
DateTimeZone: __construct getName getOffset getTransitions getLocation listAbbreviations listIdentifiers __serialize __unserialize __wakeup __set_state
  reflection agrees: true
DateInterval: __construct createFromDateString format __serialize __unserialize __wakeup __set_state
  reflection agrees: true
DatePeriod: createFromISO8601String __construct getStartDate getEndDate getDateInterval getRecurrences __serialize __unserialize __wakeup __set_state getIterator
  reflection agrees: true
