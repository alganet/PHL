--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An invalid SQLite3 authorizer answer is reported, and chained under exceptions
--FILE--
<?php
// An authorizer must answer SQLite3::OK, IGNORE or DENY. Anything else is
// reported and read as DENY -- and under enableExceptions() that report is
// the $previous of the statement failure it causes.
$quiet = new SQLite3(':memory:');
$loud = new SQLite3(':memory:');
$loud->enableExceptions(true);
foreach (['a string' => fn() => 'yes', 'another int' => fn() => 77] as $label => $answer) {
    $quiet->setAuthorizer($answer);
    var_dump(@$quiet->querySingle('SELECT 1'));
    echo error_get_last()['message'], "\n";
    $loud->setAuthorizer($answer);
    try {
        $r = $loud->querySingle('SELECT 1');
    } catch (SQLite3Exception $e) {
        echo "$label: ", $e->getMessage(), "\n";
        echo "  previous: ", $e->getPrevious()?->getMessage(), "\n";
    }
}
$loud->setAuthorizer(fn() => SQLite3::OK);
var_dump($loud->querySingle('SELECT 1'));
--EXPECT--
bool(false)
SQLite3::querySingle(): Unable to prepare statement: not authorized
a string: Unable to prepare statement: not authorized
  previous: The authorizer callback returned an invalid type: expected int
bool(false)
SQLite3::querySingle(): Unable to prepare statement: not authorized
another int: Unable to prepare statement: not authorized
  previous: The authorizer callback returned an invalid value: 77
int(1)
