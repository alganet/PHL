--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
newInstance() refuses a named argument for an attribute class with no constructor
--FILE--
<?php
#[Attribute] class NoCtor {}
#[NoCtor(1)] class A {}
#[NoCtor(x: 1)] class B {}
#[NoCtor(1, x: 2)] class C {}
foreach (['A', 'B', 'C'] as $c) {
    try { var_dump((new ReflectionClass($c))->getAttributes()[0]->newInstance()); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}

--EXPECT--
object(NoCtor)#1 (0) {
}
Error: Unknown named parameter $x
Error: Unknown named parameter $x
