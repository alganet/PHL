--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute written inside another attribute's arguments is a group of its own, not a comment
--FILE--
<?php
#[Attribute(Attribute::TARGET_ALL)]
class Note { function __construct(public $v = null) {} }
#[Note(#[Note] static function () { return "inner"; })]
function f() { return "f"; }
class C {
    #[Note(static function () { #[Note] function g() {} return "m"; })]
    public $p;
}
#[Note("#[not an attribute]")] # a comment after the group
function h() {}
$fa = (new ReflectionFunction('f'))->getAttributes()[0]->newInstance();
echo f(), " ", ($fa->v)(), "\n";
echo ((new ReflectionProperty('C', 'p'))->getAttributes()[0]->newInstance()->v)(), "\n";
echo (new ReflectionFunction('h'))->getAttributes()[0]->getArguments()[0], "\n";
--EXPECT--
f inner
m
#[not an attribute]
