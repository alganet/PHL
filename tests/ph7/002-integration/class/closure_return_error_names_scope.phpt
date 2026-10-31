--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's return-type TypeError names it under its scope class
--FILE--
<?php
class Foo {
    function inst() { return function (): array { return null; }; }
    static function stat() { return static fn(): array => null; }
}
class Other {}
$anon = new class {
    function m() { return function (): array { return null; }; }
};
$plain = function (): array { return null; };
foreach ([(new Foo)->inst(), Foo::stat(), Closure::bind((new Foo)->inst(), null, Other::class),
          $anon->m(), $plain] as $closure) {
    try {
        $closure();
    } catch (TypeError $e) {
        echo strtr($e->getMessage(), [__FILE__ => 'FILE']), "\n";
    }
}
?>
--EXPECT--
Foo::{closure:Foo::inst():3}(): Return value must be of type array, null returned
Foo::{closure:Foo::stat():4}(): Return value must be of type array, null returned
Other::{closure:Foo::inst():3}(): Return value must be of type array, null returned
class@anonymous::{closure:class@anonymous(): Return value must be of type array, null returned
{closure:FILE:10}(): Return value must be of type array, null returned
