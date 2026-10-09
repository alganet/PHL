--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two classes whose overriding signatures name each other link in either autoload order
--DESCRIPTION--
VcEnum::getCase() returns VcCase, so its declaration autoloads VcCase -- whose
getEnum() returns VcEnum, a class still settling its own pairs. php files such
a class NEARLY LINKED: a variance check reached through its autoloads can see
it, and class_exists() still cannot. The same shape with native parents is
what phpstan's reflection adapters write.
--FILE--
<?php
spl_autoload_register(function ($c) {
    echo "load $c\n";
    if ($c === 'VcCase') {
        var_dump(class_exists('VcEnum', false));
        eval('final class VcCase extends VcParentCase { function getEnum(): VcEnum { return new VcEnum; } }');
    } elseif ($c === 'VcNativeCase') {
        eval('final class VcNativeCase extends ReflectionEnumUnitCase { public function getEnum(): VcNativeEnum { throw new Exception; } }');
    }
});
class VcParentEnum { function getCase(string $n): VcParentCase { return new VcParentCase; } }
class VcParentCase { function getEnum(): VcParentEnum { return new VcParentEnum; } }
final class VcEnum extends VcParentEnum { function getCase(string $n): VcCase { return new VcCase; } }
var_dump(get_class((new VcEnum)->getCase('x')->getEnum()));
final class VcNativeEnum extends ReflectionEnum { public function getCase(string $name): VcNativeCase { throw new Exception; } }
var_dump(class_exists('VcNativeCase', false));
?>
--EXPECT--
load VcCase
bool(false)
string(6) "VcEnum"
load VcNativeCase
bool(true)
