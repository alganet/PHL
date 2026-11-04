--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Date factories refuse an abstract called class before reading arguments
--FILE--
<?php
// The date classes' static factories build the class the call named, so on an
// abstract subclass they are the "Cannot instantiate" Error -- raised before
// any argument is read, so a bad format or timestamp is never reported.
abstract class AbstractMoment extends DateTime { abstract function f(); }
abstract class AbstractFixed extends DateTimeImmutable { abstract function f(); }
abstract class AbstractRun extends DatePeriod { abstract function f(); }
$calls = [
    'createFromFormat' => fn() => AbstractMoment::createFromFormat('Y-m-d', 'not a date'),
    'createFromTimestamp' => fn() => AbstractMoment::createFromTimestamp(NAN),
    'createFromInterface' => fn() => AbstractMoment::createFromInterface(new DateTimeImmutable()),
    'createFromImmutable' => fn() => AbstractMoment::createFromImmutable(new DateTimeImmutable()),
    'immutable createFromFormat' => fn() => AbstractFixed::createFromFormat('Y', '2020'),
    'createFromMutable' => fn() => AbstractFixed::createFromMutable(new DateTime()),
    'createFromISO8601String' => fn() => AbstractRun::createFromISO8601String('not a period'),
];
foreach ($calls as $name => $call) {
    try {
        $call();
        echo "$name: built\n";
    } catch (Throwable $e) {
        echo "$name: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
createFromFormat: Error: Cannot instantiate abstract class AbstractMoment
createFromTimestamp: Error: Cannot instantiate abstract class AbstractMoment
createFromInterface: Error: Cannot instantiate abstract class AbstractMoment
createFromImmutable: Error: Cannot instantiate abstract class AbstractMoment
immutable createFromFormat: Error: Cannot instantiate abstract class AbstractFixed
createFromMutable: Error: Cannot instantiate abstract class AbstractFixed
createFromISO8601String: Error: Cannot instantiate abstract class AbstractRun
