--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure made from a function cannot be given a class scope
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Account { private string $owner = 'ana'; }
function owner_of() { return 'function'; }
$closures = [
    'first-class syntax' => owner_of(...),
    'internal function' => strlen(...),
    'fromCallable' => Closure::fromCallable('owner_of'),
    'reflection' => (new ReflectionFunction('owner_of'))->getClosure(),
    'written closure' => function () { return 'closure'; },
    'static closure' => static function () { return 'static'; },
    'arrow function' => fn() => 'arrow',
];
foreach ($closures as $label => $closure) {
    echo "$label\n";
    var_dump(Closure::bind($closure, null, Account::class) !== null);
    var_dump(Closure::bind($closure, null, null) !== null);
    var_dump(@$closure->bindTo(new Account) !== null);
}
var_dump(owner_of(...)->call(new Account));
--EXPECTF--
first-class syntax

Warning: Cannot rebind scope of closure created from function, this will be an error in PHP 9 in %s on line 15
bool(false)
bool(true)
bool(true)
internal function

Warning: Cannot rebind scope of closure created from function, this will be an error in PHP 9 in %s on line 15
bool(false)
bool(true)
bool(true)
fromCallable

Warning: Cannot rebind scope of closure created from function, this will be an error in PHP 9 in %s on line 15
bool(false)
bool(true)
bool(true)
reflection

Warning: Cannot rebind scope of closure created from function, this will be an error in PHP 9 in %s on line 15
bool(false)
bool(true)
bool(true)
written closure
bool(true)
bool(true)
bool(true)
static closure
bool(true)
bool(true)
bool(false)
arrow function
bool(true)
bool(true)
bool(true)

Warning: Cannot rebind scope of closure created from function, this will be an error in PHP 9 in %s on line 19
NULL
