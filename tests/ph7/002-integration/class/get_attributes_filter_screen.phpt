--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getAttributes() refuses an unknown filter flag and an IS_INSTANCEOF class that does not exist
--FILE--
<?php
#[Attribute] class A1 {}
#[A1] class C { #[A1] public $p; #[A1] const K = 1; #[A1] function m(#[A1] $x) {} }
#[A1] function f() {}
$targets = [new ReflectionClass(C::class), new ReflectionProperty(C::class, 'p'),
    new ReflectionClassConstant(C::class, 'K'), new ReflectionMethod(C::class, 'm'),
    new ReflectionFunction('f'), (new ReflectionMethod(C::class, 'm'))->getParameters()[0],
    new ReflectionObject(new C)];
foreach ($targets as $r) {
    try { $r->getAttributes(A1::class, 3); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    try { $r->getAttributes('Missing', ReflectionAttribute::IS_INSTANCEOF); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    echo count($r->getAttributes(A1::class, ReflectionAttribute::IS_INSTANCEOF)), "\n";
}

--EXPECT--
ValueError: ReflectionClass::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
ValueError: ReflectionProperty::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
ValueError: ReflectionClassConstant::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
ValueError: ReflectionFunctionAbstract::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
ValueError: ReflectionFunctionAbstract::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
ValueError: ReflectionParameter::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
ValueError: ReflectionClass::getAttributes(): Argument #2 ($flags) must be a valid attribute filter flag
Error: Class "Missing" not found
1
