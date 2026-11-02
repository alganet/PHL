--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure argument of a fully qualified attribute compiles inside a namespace
--FILE--
<?php
namespace N;

#[\Attr(static function () { return "class"; })]
class C {
    #[\Attr(static function () { return "method"; })]
    function m(#[\Attr(static function () { return "param"; })] $x) {}
}

#[\Attr(static function () { return "function"; })]
function f() {}

$rc = new \ReflectionClass(C::class);
$sets = [
    $rc->getAttributes(),
    $rc->getMethod('m')->getAttributes(),
    $rc->getMethod('m')->getParameters()[0]->getAttributes(),
    (new \ReflectionFunction('N\f'))->getAttributes(),
];
foreach ($sets as $attrs) {
    foreach ($attrs as $a) {
        echo $a->getName(), ": ", ($a->getArguments()[0])(), "\n";
    }
}
?>
--EXPECT--
Attr: class
Attr: method
Attr: param
Attr: function
