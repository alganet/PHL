--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionAttribute's private constructor, reached through Reflection, refuses with any arguments
--FILE--
<?php
#[Attribute]
class A {}
class Foo { #[A] public function bar() {} }
$attribute = (new ReflectionMethod(Foo::class, "bar"))->getAttributes()[0];
$rm = new ReflectionMethod($attribute, "__construct");
foreach ([[], [0, 1, 2]] as $args) {
    try { var_dump($rm->invoke($attribute, ...$args)); }
    catch (ReflectionException $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
var_dump($rm->getNumberOfParameters(), $rm->isPrivate());
try { new ReflectionAttribute(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
ReflectionException: Cannot directly instantiate ReflectionAttribute
ReflectionException: Cannot directly instantiate ReflectionAttribute
int(0)
bool(true)
Error: Call to private ReflectionAttribute::__construct() from global scope
