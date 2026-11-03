--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): an R: back-reference into a typed property is bound only when its value fits, checked strictly
--FILE--
<?php
/* php binds a typed property to the reference a payload's `R:` names only if
 * the value fits that type, checked STRICTLY: a reference another typed
 * property already holds must suit both types ("Reference with value of type
 * int held by property D::$a of type int is not compatible with property
 * D::$b of type float"), and any other value gets the plain assignment
 * refusal. This engine bound the property to whatever the reference held. */
class BrtUntypedFirst { public $a; public int $b; }
class BrtTypedFirst { public int $a; public $b; }
class BrtIntString { public int $a; public string $b; }
class BrtIntFloat { public int $a; public float $b; }
function brt_payload(string $class, string $members): string {
    return 'O:' . strlen($class) . ':"' . $class . '":2:{' . $members . '}';
}
$brtPayloads = [
    brt_payload('BrtTypedFirst', 's:1:"a";i:1;s:1:"b";R:2;'),
    brt_payload('BrtUntypedFirst', 's:1:"a";i:1;s:1:"b";R:2;'),
    brt_payload('BrtUntypedFirst', 's:1:"a";N;s:1:"b";R:2;'),
    brt_payload('BrtIntString', 's:1:"a";i:1;s:1:"b";R:2;'),
    brt_payload('BrtIntString', 's:1:"b";s:1:"x";s:1:"a";R:2;'),
    brt_payload('BrtIntFloat', 's:1:"a";i:1;s:1:"b";R:2;'),
];
foreach ($brtPayloads as $brtPayload) {
    try {
        var_dump(unserialize($brtPayload));
    } catch (TypeError $brtErr) {
        echo $brtErr->getMessage(), "\n";
    }
}
?>
--EXPECT--
object(BrtTypedFirst)#1 (2) {
  ["a"]=>
  &int(1)
  ["b"]=>
  &int(1)
}
object(BrtUntypedFirst)#1 (2) {
  ["a"]=>
  &int(1)
  ["b"]=>
  &int(1)
}
Cannot assign null to property BrtUntypedFirst::$b of type int
Cannot assign int to property BrtIntString::$b of type string
Cannot assign string to property BrtIntString::$a of type int
Reference with value of type int held by property BrtIntFloat::$a of type int is not compatible with property BrtIntFloat::$b of type float
