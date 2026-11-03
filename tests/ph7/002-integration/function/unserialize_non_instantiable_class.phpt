--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() naming an abstract class, interface, trait or enum throws the Error `new` would
--FILE--
<?php
/* php finds the class and then cannot instantiate it: "Cannot instantiate
 * abstract class C" (interface, trait, enum), thrown before any member is
 * read. This engine looked the name up as a LOADABLE class, which skips all
 * of those but the enum: the others came back as __PHP_Incomplete_Class, and
 * the enum as a hollow enum object with no case. A class the allowed_classes
 * option refuses is still the carrier, never looked up. */
abstract class UniAbstract { public $x; }
interface UniInterface {}
trait UniTrait {}
enum UniEnum { case A; }
$uniPayloads = [
    'O:11:"UniAbstract":1:{s:1:"x";i:1;}',
    'O:12:"UniInterface":0:{}',
    'O:8:"UniTrait":0:{}',
    'O:7:"UniEnum":0:{}',
    'O:23:"RecursiveFilterIterator":0:{}',
    'a:1:{i:0;O:11:"UniAbstract":0:{}}',
];
foreach ($uniPayloads as $uniPayload) {
    try {
        var_dump(unserialize($uniPayload));
    } catch (Error $uniErr) {
        echo get_class($uniErr), ': ', $uniErr->getMessage(), "\n";
    }
}
var_dump(get_class(unserialize('O:11:"UniAbstract":0:{}', ['allowed_classes' => false])));
?>
--EXPECT--
Error: Cannot instantiate abstract class UniAbstract
Error: Cannot instantiate interface UniInterface
Error: Cannot instantiate trait UniTrait
Error: Cannot instantiate enum UniEnum
Error: Cannot instantiate abstract class RecursiveFilterIterator
Error: Cannot instantiate abstract class UniAbstract
string(22) "__PHP_Incomplete_Class"
