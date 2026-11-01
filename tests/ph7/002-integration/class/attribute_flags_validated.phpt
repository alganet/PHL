--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
newInstance() refuses a non-int or out-of-range #[Attribute] flags argument
--FILE--
<?php
#[Attribute("foo")]
class Str { }
#[Attribute(-1)]
class Neg { }
#[Attribute(256)]
class Big { }
#[Attribute(Attribute::TARGET_CLASS | Attribute::IS_REPEATABLE)]
class Fine { }
#[Str] #[Neg] #[Big] #[Fine]
class Foo { }
foreach ((new ReflectionClass(Foo::class))->getAttributes() as $a) {
    try { var_dump(get_class($a->newInstance())); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}

--EXPECT--
Error: Attribute::__construct(): Argument #1 ($flags) must be of type int, string given
Error: Invalid attribute flags specified
Error: Invalid attribute flags specified
string(4) "Fine"
