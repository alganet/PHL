--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateInterval restore refuses a date_string the parser cannot read
--FILE--
<?php
// A from-string DateInterval restored by __set_state() or __unserialize() hands
// its date_string to the date parser first. A string the parser cannot read is
// an Error naming the byte -- and the interval it was restored onto is left as
// it was. A string with an absolute part (a date, a time) restores as the empty
// interval, and a relative one restores its units.
$show = function (DateInterval $i) {
    $d = new DateTime('2020-01-01 00:00 UTC');
    $d->add($i);
    return $d->format('Y-m-d H:i');
};
foreach (['+1 day 2 hours', 'next monday', '2020-01-01', '10:00', 'wrong', '2023-01-16-foobar$*', ''] as $s) {
    $props = ['from_string' => true, 'date_string' => $s];
    try {
        $r = $show(DateInterval::__set_state($props));
        echo "set_state '$s': $r\n";
    } catch (Error $e) {
        echo "set_state '$s': ", $e->getMessage(), "\n";
    }
    $i = DateInterval::createFromDateString('+3 hours');
    try {
        $i->__unserialize($props);
        echo "unserialize '$s': ", $show($i), "\n";
    } catch (Error $e) {
        echo "unserialize '$s': ", $e->getMessage(), "\n";
        echo "  kept: ", $show($i), "\n";
    }
}
--EXPECT--
set_state '+1 day 2 hours': 2020-01-02 02:00
unserialize '+1 day 2 hours': 2020-01-02 02:00
set_state 'next monday': 2020-01-06 00:00
unserialize 'next monday': 2020-01-06 00:00
set_state '2020-01-01': 2020-01-01 00:00
unserialize '2020-01-01': 2020-01-01 00:00
set_state '10:00': 2020-01-01 00:00
unserialize '10:00': 2020-01-01 00:00
set_state 'wrong': Unknown or bad format (wrong) at position 0 (w) while unserializing: The timezone could not be found in the database
unserialize 'wrong': Unknown or bad format (wrong) at position 0 (w) while unserializing: The timezone could not be found in the database
  kept: 2020-01-01 03:00
set_state '2023-01-16-foobar$*': Unknown or bad format (2023-01-16-foobar$*) at position 10 (-) while unserializing: Unexpected character
unserialize '2023-01-16-foobar$*': Unknown or bad format (2023-01-16-foobar$*) at position 10 (-) while unserializing: Unexpected character
  kept: 2020-01-01 03:00
set_state '': Unknown or bad format () at position 0 ( ) while unserializing: Empty string
unserialize '': Unknown or bad format () at position 0 ( ) while unserializing: Empty string
  kept: 2020-01-01 03:00
