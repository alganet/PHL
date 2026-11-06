--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionParameter::getClass() resolves a closure's self and parent against its bound scope
--FILE--
<?php
class Base {}
class Child extends Base {}
class Orphan {}

$cases = [
    'unbound self'       => function (self $x) {},
    'unbound parent'     => function (parent $x) {},
    'bound self'         => (function (self $x) {})->bindTo(new Child, Child::class),
    'bound parent'       => (function (parent $x) {})->bindTo(new Child, Child::class),
    'parent, no parent'  => (function (parent $x) {})->bindTo(new Orphan, Orphan::class),
];
foreach ($cases as $label => $closure) {
    $param = (new ReflectionFunction($closure))->getParameters()[0];
    try {
        $name = @$param->getClass()->name;
        echo $label, ': ', $name, "\n";
    } catch (ReflectionException $e) {
        echo $label, ': ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
unbound self: Parameter uses "self" as type but function is not a class member
unbound parent: Parameter uses "parent" as type but function is not a class member
bound self: Child
bound parent: Base
parent, no parent: Parameter uses "parent" as type although class does not have a parent
