--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Closure::getCurrent() answers the closure whose body is running
--DESCRIPTION--
php 8.5's Closure::getCurrent() returns the Closure object that called it --
reached directly, through call_user_func(), __invoke(), array_map(), as a
bound copy, or as the body of a generator it returned. Anywhere else (the
top level, a named function, a first-class callable made from a method, an
eval()'d chunk) it is "Current function is not a closure". The method did
not exist here.
--FILE--
<?php
$fact = function ($n) { $self = Closure::getCurrent(); return $n <= 1 ? 1 : $n * $self($n - 1); };
var_dump($fact(5));
$g = fn() => Closure::getCurrent();
var_dump($g() === $g);
$f = function () { return Closure::getCurrent(); };
var_dump(call_user_func($f) === $f, $f->__invoke() === $f, call_user_func([$f, '__invoke']) === $f, array_map($f, [1])[0] === $f);
class K { public $v = 3; function m() { return Closure::getCurrent(); } }
$b = $f->bindTo(new K); var_dump($b() === $b, $b() === $f);
$gen = (function () { yield Closure::getCurrent(); })(); var_dump($gen->current() instanceof Closure);
$h = function () { return (function () { return Closure::getCurrent(); })(); }; var_dump($h() instanceof Closure);
function plain() { return Closure::getCurrent(); }
$m = (new K)->m(...);
$e = function () { return eval('return Closure::getCurrent();'); };
foreach (['global' => fn() => null, 'plain' => 'plain', 'method fcc' => $m, 'eval' => $e] as $k => $c) {
    try {
        $k === 'global' ? Closure::getCurrent() : $c();
        echo "$k: no error\n";
    } catch (Error $err) {
        echo "$k: ", get_class($err), ': ', $err->getMessage(), "\n";
    }
}
$r = new ReflectionMethod('Closure', 'getCurrent');
var_dump($r->isStatic(), (string) $r->getReturnType());
echo implode(' ', array_map(fn($m) => $m->name, (new ReflectionClass('Closure'))->getMethods())), "\n";
--EXPECT--
int(120)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(false)
bool(true)
bool(true)
global: Error: Current function is not a closure
plain: Error: Current function is not a closure
method fcc: Error: Current function is not a closure
eval: Error: Current function is not a closure
bool(true)
string(7) "Closure"
__construct bind bindTo call fromCallable getCurrent __invoke
