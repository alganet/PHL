--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A date subclass that declares __debugInfo is dumped by it
--FILE--
<?php
// A subclass of a date class that declares __debugInfo() is shown by that
// method in var_dump() and print_r() -- php's date classes present their state
// through the properties handler, which a user's __debugInfo() overrides. The
// (array) cast and var_export() still show the date state.
class Stamp extends DateTimeImmutable {
    public function __debugInfo(): array { return ['at' => $this->format('Y-m-d')]; }
}
class Zone extends DateTimeZone {
    public function __debugInfo(): array { return ['zone' => $this->getName()]; }
}
class Gap extends DateInterval {
    public function __debugInfo(): array { return ['days' => $this->d]; }
}
class Run extends DatePeriod {
    public function __debugInfo(): array { return ['n' => $this->recurrences]; }
}
class Bare extends DateTime {
    public function __construct() {}
    public function __debugInfo(): array { return ['bare' => true]; }
}
$utc = new DateTimeZone('UTC');
$objs = [
    new Stamp('2020-02-03', $utc),
    new Zone('Europe/Lisbon'),
    new Gap('P4D'),
    new Bare(),
    new Run(new DateTimeImmutable('2020-01-01', $utc), new DateInterval('P1D'), 2),
];
foreach ($objs as $o) {
    var_dump($o);
    print_r($o);
    echo "\n";
}
var_dump(array_keys((array) $objs[0]));
var_export($objs[1]);
echo "\n";
--EXPECT--
object(Stamp)#2 (1) {
  ["at"]=>
  string(10) "2020-02-03"
}
Stamp Object
(
    [at] => 2020-02-03
)

object(Zone)#3 (1) {
  ["zone"]=>
  string(13) "Europe/Lisbon"
}
Zone Object
(
    [zone] => Europe/Lisbon
)

object(Gap)#4 (1) {
  ["days"]=>
  int(4)
}
Gap Object
(
    [days] => 4
)

object(Bare)#5 (1) {
  ["bare"]=>
  bool(true)
}
Bare Object
(
    [bare] => 1
)

object(Run)#6 (1) {
  ["n"]=>
  int(3)
}
Run Object
(
    [n] => 3
)

array(3) {
  [0]=>
  string(4) "date"
  [1]=>
  string(13) "timezone_type"
  [2]=>
  string(8) "timezone"
}
\Zone::__set_state(array(
   'timezone_type' => 3,
   'timezone' => 'Europe/Lisbon',
))
