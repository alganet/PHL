--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure written in an attribute is named after the function, method or closure it decorates
--FILE--
<?php
namespace N;

#[\Attr(static function () {})]
class C {
    #[\Attr(static function () {})]
    public $p;
    #[\Attr(static function () {
        return static function () {};
    })]
    function m(#[\Attr(static function () {})] $x) {}
}

#[\Attr(static function () {})]
function f() {}

$fn = #[\Attr(static function () {})] function () {};

function show(array $attrs) {
    foreach ($attrs as $a) {
        $c = $a->getArguments()[0];
        echo str_replace(__FILE__, "FILE", (new \ReflectionFunction($c))->getName()), "\n";
    }
}
$rc = new \ReflectionClass(C::class);
show($rc->getAttributes());
show($rc->getProperty('p')->getAttributes());
show($rc->getMethod('m')->getAttributes());
show($rc->getMethod('m')->getParameters()[0]->getAttributes());
show((new \ReflectionFunction('N\f'))->getAttributes());
show((new \ReflectionFunction($fn))->getAttributes());
// a closure inside an attribute's closure is named after that closure
$inner = ($rc->getMethod('m')->getAttributes()[0]->getArguments()[0])();
echo (new \ReflectionFunction($inner))->getName(), "\n";
?>
--EXPECT--
{closure:FILE:4}
{closure:FILE:6}
{closure:N\C::m():8}
{closure:N\C::m():11}
{closure:N\f():14}
{closure:{closure:FILE:17}:17}
{closure:{closure:N\C::m():8}:9}
