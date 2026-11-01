--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute argument that throws stops getArguments() and newInstance()
--FILE--
<?php
#[Attribute]
class A { function __construct($x) {} }
#[A(Foo::BAR)]
class B {}
try { var_dump((new ReflectionClass(B::class))->getAttributes()[0]->getArguments()); } catch (Error $e) { echo "caught ", $e->getMessage(), "\n"; }
try { var_dump((new ReflectionClass(B::class))->getAttributes()[0]->newInstance()); } catch (Error $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "end\n";
?>
<?php
#[Attribute(Missing::FLAGS)]
class Bad {}
#[Bad]
class Uses {}
try { (new ReflectionClass(Uses::class))->getAttributes()[0]->newInstance(); } catch (Error $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "end2\n";

--EXPECT--
caught Class "Foo" not found
caught Class "Foo" not found
end
caught Class "Missing" not found
end2
