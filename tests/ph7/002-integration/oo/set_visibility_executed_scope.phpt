--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set visibility is decided against the executed scope and its refusal names the called one
--FILE--
<?php
class P {
    public function __construct(public private(set) int $id = 0) {}
    public function bump() { $this->id++; }
    public static function poke($o) { $o->id = 9; }
}
class Q extends P {
    public function own() { $this->id = 7; }
}
$q = new Q(5);
$q->bump();
echo $q->id, "\n";
foreach ([
    'own'    => fn() => $q->own(),
    'global' => function () use ($q) { $q->id = 1; },
    'unset'  => function () { $o = (new ReflectionClass('Q'))->newInstanceWithoutConstructor(); unset($o->id); },
    'Q::poke'=> fn() => Q::poke(new Q),
] as $k => $f) {
    try { $f(); echo "$k ok\n"; } catch (Error $e) { echo "$k: ", $e->getMessage(), "\n"; }
}
class R { public protected(set) readonly int $r; protected private(set) int $h = 0; public function __construct() {} }
class S extends R { public function setH() { $this->h = 1; } }
class T { public static function w($o) { $o->r = 1; } }
class U extends T {}
foreach ([
    'U::w'   => fn() => U::w(new R),
    'S::setH'=> fn() => (new S)->setH(),
] as $k => $f) {
    try { $f(); echo "$k ok\n"; } catch (Error $e) { echo "$k: ", $e->getMessage(), "\n"; }
}
?>
--EXPECT--
6
own: Cannot modify private(set) property P::$id from scope Q
global: Cannot modify private(set) property P::$id from global scope
unset: Cannot unset private(set) property P::$id from global scope
Q::poke ok
U::w: Cannot modify protected(set) readonly property R::$r from scope U
S::setH: Cannot modify private(set) property R::$ from scope S
