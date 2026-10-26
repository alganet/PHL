--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure in an attribute's arguments does not take that attribute group as its own
--FILE--
<?php
#[Attribute]
class Note { function __construct(public $cb = null) {} }
#[Note(static function () { return "inner"; })]
function f() { return "f"; }
$attrs = (new ReflectionFunction('f'))->getAttributes();
echo count($attrs), " ", f(), " ", ($attrs[0]->newInstance()->cb)(), "\n";
class C {
    #[Note(static function () { return "m"; })]
    public function m() {}
}
echo ((new ReflectionMethod('C', 'm'))->getAttributes()[0]->newInstance()->cb)(), "\n";
--EXPECT--
1 f inner
m
