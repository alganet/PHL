--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateInterval::createFromDateString builds a DateInterval on a subclass too
--FILE--
<?php
// DateInterval::createFromDateString() is not late-bound: called on a
// subclass, it still builds a plain DateInterval -- unlike the date classes'
// factories, which build the class the call named.
class Span extends DateInterval {}
class Moment extends DateTime {}
echo get_class(Span::createFromDateString('+2 days')), "\n";
echo get_class(DateInterval::createFromDateString('+2 days')), "\n";
echo Span::createFromDateString('+2 days')->d, "\n";
echo get_class(Moment::createFromFormat('Y-m-d', '2020-01-01')), "\n";
echo get_class(date_interval_create_from_date_string('+1 hour')), "\n";
--EXPECT--
DateInterval
DateInterval
2
Moment
DateInterval
