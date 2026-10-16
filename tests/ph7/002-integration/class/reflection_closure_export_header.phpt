--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's ReflectionFunction export names it {closure:...} and prints its scope
--DESCRIPTION--
php's export header for a closure is `Closure [ <user> [static ]public method
{closure:SCOPE:LINE} ]` when it has a class scope and `[static ]function` when
it has none. Here every closure printed the engine's lookup key
(`[closure_0]`) as a plain `function`, whatever its scope or staticness.
--FILE--
<?php
class K {
    function m() { return function () {}; }
    function st() { return static function () {}; }
    static function s() { return fn() => 1; }
}
function outer() { return function ($a) {}; }
$show = function ($f) {
    $lines = explode("\n", (string) new ReflectionFunction($f));
    echo str_replace(__FILE__, 'F', $lines[0]), "\n";
};
$show(function () {});
$show(fn() => 2);
$show(static fn() => 3);
$show((new K)->m());
$show((new K)->st());
$show(K::s());
$show(outer());
$show((new K)->m()->bindTo(null, null));
$show(Closure::bind(function () {}, null, K::class));
--EXPECT--
Closure [ <user> function {closure:F:12} ] {
Closure [ <user> function {closure:F:13} ] {
Closure [ <user> static function {closure:F:14} ] {
Closure [ <user> public method {closure:K::m():3} ] {
Closure [ <user> static public method {closure:K::st():4} ] {
Closure [ <user> public method {closure:K::s():5} ] {
Closure [ <user> function {closure:outer():7} ] {
Closure [ <user> function {closure:K::m():3} ] {
Closure [ <user> public method {closure:F:20} ] {
