--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
add() applies a from-string interval's weekday and special relatives; sub() refuses them
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's add() applies the whole relative vector of a createFromDateString()
 * interval -- a weekday, `+N weekdays`, `first monday of` -- moving the date
 * and keeping the time of day; a bare `first/last day of` is not applied.
 * sub() refuses a weekday or special relative: an exception from the
 * method, a warning (date unchanged) from date_sub(). */
date_default_timezone_set("UTC");
foreach (["last thursday of next month", "first monday of next month", "next friday", "+1 weekday", "last day of next month", "first day of +2 months", "+1 month", "tuesday", "+2 weekdays", "last day of"] as $s) { $i = DateInterval::createFromDateString($s); $d = new DateTime("2007-12-31 10:20:30.5"); echo str_pad($s, 30); try { echo (clone $d)->add($i)->format("Y-m-d H:i:s.u"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(); } echo " | "; try { echo (clone $d)->sub($i)->format("Y-m-d H:i:s.u"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(); } echo " | ", (new DateTimeImmutable("2007-12-31 10:20:30.5"))->add($i)->format("Y-m-d H:i"), "\n"; }
$d = date_create("2020-01-01");
var_dump(date_sub($d, DateInterval::createFromDateString("next friday"))->format("Y-m-d"));
--EXPECTF--
last thursday of next month   2008-01-31 10:20:30.500000 | DateInvalidOperationException: DateTime::sub(): Only non-special relative time specifications are supported for subtraction | 2008-01-31 10:20
first monday of next month    2008-01-07 10:20:30.500000 | DateInvalidOperationException: DateTime::sub(): Only non-special relative time specifications are supported for subtraction | 2008-01-07 10:20
next friday                   2008-01-04 10:20:30.500000 | DateInvalidOperationException: DateTime::sub(): Only non-special relative time specifications are supported for subtraction | 2008-01-04 10:20
+1 weekday                    2008-01-01 10:20:30.500000 | DateInvalidOperationException: DateTime::sub(): Only non-special relative time specifications are supported for subtraction | 2008-01-01 10:20
last day of next month        2008-01-31 10:20:30.500000 | 2007-12-01 10:20:30.500000 | 2008-01-31 10:20
first day of +2 months        2008-03-02 10:20:30.500000 | 2007-10-31 10:20:30.500000 | 2008-03-02 10:20
+1 month                      2008-01-31 10:20:30.500000 | 2007-12-01 10:20:30.500000 | 2008-01-31 10:20
tuesday                       2008-01-01 10:20:30.500000 | DateInvalidOperationException: DateTime::sub(): Only non-special relative time specifications are supported for subtraction | 2008-01-01 10:20
+2 weekdays                   2008-01-02 10:20:30.500000 | DateInvalidOperationException: DateTime::sub(): Only non-special relative time specifications are supported for subtraction | 2008-01-02 10:20
last day of                   2007-12-31 10:20:30.500000 | 2007-12-31 10:20:30.500000 | 2007-12-31 10:20

Warning: date_sub(): Only non-special relative time specifications are supported for subtraction in %s on line 10
string(10) "2020-01-01"
