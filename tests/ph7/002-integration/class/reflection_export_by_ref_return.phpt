--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference function's export marks its name with &
--DESCRIPTION--
php's Reflection export writes a function, closure or method that returns by
reference as `function &name` / `method &name` -- the fabricated __invoke of
such a closure included. Here the `&` was missing, though returnsReference()
answered true.
--FILE--
<?php
function &f() { static $a; return $a; }
class K {
    static function &s() { static $c; return $c; }
    private function &p(array &$arr = [1]): ?array { return $arr; }
    public function plain() {}
}
$head = function ($r) { echo str_replace(__FILE__, 'F', explode("\n", (string) $r)[0]), "\n"; };
$head(new ReflectionFunction('f'));
$head(new ReflectionFunction(function &() { $x = 1; return $x; }));
$head(new ReflectionMethod('K', 's'));
$head(new ReflectionMethod('K', 'p'));
$head(new ReflectionMethod('K', 'plain'));
$head(new ReflectionMethod(function &() { $y = 1; return $y; }, '__invoke'));
var_dump((new ReflectionMethod('K', 'p'))->returnsReference());
--EXPECT--
Function [ <user> function &f ] {
Closure [ <user> function &{closure:F:10} ] {
Method [ <user> static public method &s ] {
Method [ <user> private method &p ] {
Method [ <user> public method plain ] {
Method [ <internal> public method &__invoke ] {
bool(true)
