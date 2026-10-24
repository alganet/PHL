--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionClass::getTraitAliases() lists each rename the class's own use block made
--FILE--
<?php
trait TaA { function a() {} function b() {} } trait TaB { function a() {} }
class TaC { use TaA, TaB { TaB::a insteadof TaA; TaA::a as aa; b as protected; b as public bb; TaA::b as cc; } }
class TaD extends TaC { use TaB { a as da; } }
class TaE extends TaC {}
interface TaI {}
foreach (["TaC", "TaD", "TaE", "TaA", "TaI"] as $ta_c) echo $ta_c, " ", json_encode((new ReflectionClass($ta_c))->getTraitAliases()), "\n";
--EXPECT--
TaC {"aa":"TaA::a","bb":"TaA::b","cc":"TaA::b"}
TaD {"da":"TaB::a"}
TaE []
TaA []
TaI []
