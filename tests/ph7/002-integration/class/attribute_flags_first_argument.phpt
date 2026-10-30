--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute class takes its target mask from its first argument
--FILE--
<?php
#[Attribute(not_flags: Attribute::TARGET_CLASS)]
class A1 {}
#[Attribute(flags: Attribute::TARGET_FUNCTION)]
class A2 {}
#[Attribute(Attribute::TARGET_CLASS)]
class A3 {}
#[Attribute]
class A4 {}
#[A1] #[A2] #[A3] #[A4]
function test() {}
foreach ((new ReflectionFunction('test'))->getAttributes() as $a) {
    try { $a->newInstance(); echo $a->getName(), " ok\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
}
--EXPECT--
Attribute "A1" cannot target function (allowed targets: class)
A2 ok
Attribute "A3" cannot target function (allowed targets: class)
A4 ok
