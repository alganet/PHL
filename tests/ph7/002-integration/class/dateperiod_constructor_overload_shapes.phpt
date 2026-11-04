--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod constructor overloads parse their int slots quietly
--FILE--
<?php
// DatePeriod's constructor is three overloads php tries in turn, each a quiet
// parse: (start, interval, count [, options]), (start, interval, end
// [, options]) and (iso string [, options]). An int slot takes what an int
// parameter would -- a numeric string, a bool, an integral float -- and an
// argument no overload takes, or one argument too many, is the TypeError that
// lists all three.
$start = new DateTimeImmutable('2022-02-01 00:00', new DateTimeZone('UTC'));
$end = new DateTimeImmutable('2022-02-04 00:00', new DateTimeZone('UTC'));
$iv = new DateInterval('P1D');
$iso = 'R2/2022-02-01T00:00:00Z/P1D';
$shapes = [
    'iso, int options' => [$iso, DatePeriod::EXCLUDE_START_DATE],
    'iso, string options' => [$iso, '1'],
    'iso, bool options' => [$iso, true],
    'iso, float options' => [$iso, 1.0],
    'iso, word options' => [$iso, 'one'],
    'iso, array options' => [$iso, []],
    'iso, object options' => [$iso, $iv],
    'iso, two more' => [$iso, 0, 0],
    'int as iso' => [5],
    'count' => [$start, $iv, 2],
    'string count' => [$start, $iv, '2'],
    'float count' => [$start, $iv, 2.0],
    'word count' => [$start, $iv, 'two'],
    'end, string options' => [$start, $iv, $end, '2'],
    'end, word options' => [$start, $iv, $end, 'x'],
    'count, one more' => [$start, $iv, 2, 0, 0],
    'string start' => ['2022-02-01', $iv, 2],
];
foreach ($shapes as $name => $args) {
    try {
        $p = @new DatePeriod(...$args);
        $dates = [];
        foreach ($p as $d) {
            $dates[] = $d->format('d');
        }
        echo "$name: ", implode(' ', $dates), "\n";
    } catch (Throwable $e) {
        echo "$name: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
iso, int options: 02 03
iso, string options: 02 03
iso, bool options: 02 03
iso, float options: 02 03
iso, word options: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
iso, array options: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
iso, object options: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
iso, two more: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
int as iso: DateMalformedPeriodStringException: Unknown or bad format (5)
count: 01 02 03
string count: 01 02 03
float count: 01 02 03
word count: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
end, string options: 01 02 03 04
end, word options: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
count, one more: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
string start: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
