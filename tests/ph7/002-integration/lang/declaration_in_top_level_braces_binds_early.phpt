--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A function or class written inside a plain { } block at the top level is bound when the file compiles, as one outside it is; inside an if, a declare body or a function it is bound when execution reaches it
--FILE--
<?php
var_dump(class_exists('A', false), function_exists('f'), class_exists('B', false));
{ class A {} function f() {} }
{ { class B extends A {} } }
var_dump(class_exists('C', false));
if (true) { { class C {} } }
var_dump(class_exists('C', false));
var_dump(class_exists('D', false));
declare(ticks=0) { class D {} }
var_dump(class_exists('D', false));
function g() { { function h() {} } }
var_dump(function_exists('h'));
g();
var_dump(function_exists('h'));
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
