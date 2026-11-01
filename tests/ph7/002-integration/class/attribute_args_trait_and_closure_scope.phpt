--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Attribute arguments on a trait member or a closure resolve self:: in the using class or the closure's scope
--FILE--
<?php
#[Attribute(Attribute::TARGET_ALL)]
class A1 { function __construct(...$a) {} }
trait T1 { #[A1(self::class, self::FOO)] public function foo(#[A1(self::FOO)] $p) {} }
class C2 { use T1; private const FOO = 'c2'; }
$m = (new ReflectionClass(C2::class))->getMethod('foo');
print_r($m->getAttributes()[0]->getArguments());
print_r($m->getParameters()[0]->getAttributes()[0]->getArguments());
try { (new ReflectionClass(T1::class))->getMethod('foo')->getAttributes()[0]->getArguments(); }
catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
class Other { private const FOO = 'other'; }
class C1 {
    private const FOO = 'c1';
    static function make() { return #[A1(self::class, self::FOO)] function (#[A1(self::FOO)] $p) {}; }
}
foreach ([C1::make(), C1::make()->bindTo(null, Other::class)] as $fn) {
    $rf = new ReflectionFunction($fn);
    print_r($rf->getAttributes()[0]->getArguments());
    print_r($rf->getParameters()[0]->getAttributes()[0]->getArguments());
}
#[A1(PHP_VERSION_ID > 0)]
function plain() {}
print_r((new ReflectionFunction('plain'))->getAttributes()[0]->getArguments());

--EXPECT--
Array
(
    [0] => C2
    [1] => c2
)
Array
(
    [0] => c2
)
Error: Undefined constant self::FOO
Array
(
    [0] => C1
    [1] => c1
)
Array
(
    [0] => c1
)
Array
(
    [0] => Other
    [1] => other
)
Array
(
    [0] => other
)
Array
(
    [0] => 1
)
