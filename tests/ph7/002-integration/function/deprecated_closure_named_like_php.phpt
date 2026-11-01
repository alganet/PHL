--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated closure is named as php names a closure, and by its scope
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$plain = #[\Deprecated] function () { return 1; };
$arrow = #[\Deprecated("use other()")] fn() => 2;
class Box {
    public function make() {
        return #[\Deprecated(since: "1.5")] static function () { return 3; };
    }
}
echo $plain(), $arrow(), (new Box)->make()(), "\n";
$bound = Closure::bind(#[\Deprecated] function () { return 4; }, null, Box::class);
echo $bound(), "\n";
class Box2 { public function make() { return #[\Deprecated] function () { return 5; }; } }
$c = (new Box2)->make();
$u = Closure::bind($c, null, null);
echo $c(), $u(), "\n";
--EXPECTF--

Deprecated: Function {closure:%s:2}() is deprecated in %s on line 9
1
Deprecated: Function {closure:%s:3}() is deprecated, use other() in %s on line 9
2
Deprecated: Method Box::{closure:Box::make():6}() is deprecated since 1.5 in %s on line 9
3

Deprecated: Method Box::{closure:%s:10}() is deprecated in %s on line 11
4

Deprecated: Method Box2::{closure:Box2::make():12}() is deprecated in %s on line 15
5
Deprecated: Function {closure:Box2::make():12}() is deprecated in %s on line 15
5
