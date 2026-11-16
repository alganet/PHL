--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod::__construct declares four parameters, and its body refuses every wrong count itself
--DESCRIPTION--
php declares DatePeriod's constructor as ($start, $interval, $end, $options)
-- untyped, the last three optional with no default value -- and enforces
neither end of the count: no arguments, one, or five all reach the body and
its one three-shape TypeError. Reflection here reported no parameters at
all, because a declared signature would have enforced the count.
--FILE--
<?php
$s = new DateTime('2020-01-01'); $i = new DateInterval('P1D');
foreach ([[], [$s], [$s, $i, 2, 0, 5], [$s, $i, 2], [$s, $i, new DateTime('2020-01-04'), DatePeriod::EXCLUDE_START_DATE]] as $args) {
    try {
        $p = new DatePeriod(...$args);
        echo count($args), ": ", count(iterator_to_array($p)), " dates\n";
    } catch (Throwable $e) {
        echo count($args), ": ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
$m = new ReflectionMethod('DatePeriod', '__construct');
echo $m->getNumberOfParameters(), " ", $m->getNumberOfRequiredParameters(), "\n";
foreach ($m->getParameters() as $p) {
    echo $p->getName(), " optional=", var_export($p->isOptional(), true), " default=", var_export($p->isDefaultValueAvailable(), true), "\n";
}
echo $m;
try { new DatePeriod(start: $s, interval: $i, end: 1); echo "named ok\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
?>
--EXPECT--
0: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
1: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
5: TypeError: DatePeriod::__construct() accepts (DateTimeInterface, DateInterval, int [, int]), or (DateTimeInterface, DateInterval, DateTime [, int]), or (string [, int]) as arguments
3: 3 dates
4: 2 dates
4 1
start optional=false default=false
interval optional=true default=false
end optional=true default=false
options optional=true default=false
Method [ <internal:date, ctor> public method __construct ] {

  - Parameters [4] {
    Parameter #0 [ <required> $start ]
    Parameter #1 [ <optional> $interval = <default> ]
    Parameter #2 [ <optional> $end = <default> ]
    Parameter #3 [ <optional> $options = <default> ]
  }
}
named ok