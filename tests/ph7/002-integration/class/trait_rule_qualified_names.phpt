--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait rule names its traits by a fully qualified or namespace-relative name
--FILE--
<?php
namespace N\M;
trait A { public function m(){ echo __METHOD__, PHP_EOL; } }
trait B { public function m(){ echo __METHOD__, PHP_EOL; } }
class One { use A, B { A::m insteadof \N\M\B; } }
class Two { use A, B { \N\M\A::m insteadof B; namespace\B::m as bm; } }
class Three { use A, B { namespace\B::m insteadof namespace\A; \N\M\A::m as private am; } }
class Four { use A, B { \N\M\B::m insteadof \N\M\A; } }
(new One)->m();
$t = new Two; $t->m(); $t->bm();
(new Three)->m();
(new Four)->m();
var_dump((new \ReflectionMethod(Three::class, 'am'))->isPrivate());
--EXPECT--
N\M\A::m
N\M\A::m
N\M\B::m
N\M\B::m
N\M\B::m
bool(true)
