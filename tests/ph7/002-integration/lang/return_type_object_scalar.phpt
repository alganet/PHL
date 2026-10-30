--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A scalar returned from an object return type is a TypeError, not a stdClass
--FILE--
<?php
function a(): object { return 12345; }
function b(): object { return "s"; }
function c(): object { return 1.5; }
function d(): object { return true; }
function e(): ?object { return []; }
function &f(): object { static $v = 7; return $v; }
class T { function m(): object { return 1; } }
$g = fn(): object => 3;
$anon = new class extends T { function m(): object { return 2; } };
foreach (['a', 'b', 'c', 'd', 'e', 'f', [new T, 'm'], $g, [$anon, 'm']] as $call) {
    try {
        var_dump($call());
    } catch (TypeError $ex) {
        echo preg_replace('/^\{closure:[^}]*\}/', '{closure}', $ex->getMessage()), "\n";
    }
}
function ok(): object { return new ArrayObject([]); }
var_dump(get_class(ok()));
--EXPECT--
a(): Return value must be of type object, int returned
b(): Return value must be of type object, string returned
c(): Return value must be of type object, float returned
d(): Return value must be of type object, true returned
e(): Return value must be of type ?object, array returned
f(): Return value must be of type object, int returned
T::m(): Return value must be of type object, int returned
{closure}(): Return value must be of type object, int returned
T@anonymous::m(): Return value must be of type object, int returned
string(11) "ArrayObject"
