--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure cannot be bound into an internal class's scope
--DESCRIPTION--
php refuses to move a closure into the scope of an internal class -- stdClass,
ArrayObject, Closure itself -- unless that already is its scope: "Cannot bind
closure to scope of internal class X, this will be an error in PHP 9" and a
NULL. Closure::call() asks for its new $this's class, so it is refused for an
internal receiver. A user subclass of one is fine, and so is a $this-only
rebind that keeps the scope. Here every such binding went through.
--FILE--
<?php
set_error_handler(function ($n, $m) { echo "warning: $m\n"; return true; });
$f = function () { return get_class($this); };
class U {}
class E extends ArrayObject {}
var_dump($f->call(new stdClass));
var_dump($f->call(new ArrayObject));
var_dump($f->call(new U));
var_dump($f->call(new E));
var_dump($f->bindTo(new stdClass)());
var_dump(Closure::bind($f, new stdClass, stdClass::class));
var_dump(Closure::bind(fn() => 1, null, 'arrayobject'));
var_dump(Closure::bind(fn() => 1, null, 'Closure'));
var_dump((fn() => 1)->bindTo(null, 'Exception'));
$m = Closure::fromCallable([new ArrayObject([1, 2]), 'count']);
var_dump($m->bindTo(new ArrayObject([1]))());
--EXPECT--
warning: Cannot bind closure to scope of internal class stdClass, this will be an error in PHP 9
NULL
warning: Cannot bind closure to scope of internal class ArrayObject, this will be an error in PHP 9
NULL
string(1) "U"
string(1) "E"
string(8) "stdClass"
warning: Cannot bind closure to scope of internal class stdClass, this will be an error in PHP 9
NULL
warning: Cannot bind closure to scope of internal class ArrayObject, this will be an error in PHP 9
NULL
warning: Cannot bind closure to scope of internal class Closure, this will be an error in PHP 9
NULL
warning: Cannot bind closure to scope of internal class Exception, this will be an error in PHP 9
NULL
int(1)
