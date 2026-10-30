--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class reaches its own private method on a subclass that redeclares the name
--FILE--
<?php
class Bar {
    public function pub() { $this->priv(); }
    public function viaCallable() { call_user_func([$this, 'priv']); [$this, 'priv'](); }
    public function viaClosure() { (function () { $this->priv(); })(); (fn() => $this->priv())(); }
    public function viaStatic() { static::spriv(); self::spriv(); }
    public function viaString() { $m = 'priv'; $this->$m(); }
    private function priv() { echo "Bar::priv()\n"; }
    private static function spriv() { echo "Bar::spriv()\n"; }
}
class Foo extends Bar {
    public function priv() { echo "Foo::priv()\n"; }
    public static function spriv() { echo "Foo::spriv()\n"; }
}
class Baz extends Foo {}
$o = new Foo; $o->pub(); $o->priv(); $o->viaCallable(); $o->viaClosure(); $o->viaString();
try { $o->viaStatic(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
(new Baz)->pub();
trait T { private function tp() { echo "T::tp in ", static::class, "\n"; } public function callTp() { $this->tp(); } }
class U { use T; }
class V extends U { public function tp() { echo "V::tp\n"; } }
(new V)->callTp();
class P { private function m() { return "P"; } public function run(P $other) { return $other->m(); } }
class Q extends P { public function m() { return "Q"; } }
echo (new P)->run(new Q), "\n";

class Bar2 {
    public function fcc() { ($this->priv(...))(); }
    public function fromCallable() { Closure::fromCallable([$this, 'priv'])(); }
    public function viaMap() { array_map([$this, 'priv'], [1]); }
    public function isCallable() { var_dump(is_callable([$this, 'priv'])); }
    private function priv($x = null) { echo "Bar2::priv()\n"; }
}
class Foo2 extends Bar2 { public function priv($x = null) { echo "Foo2::priv()\n"; } }
$o = new Foo2;
$o->fcc(); $o->fromCallable(); $o->viaMap(); $o->isCallable();
--EXPECT--
Bar::priv()
Foo::priv()
Bar::priv()
Bar::priv()
Bar::priv()
Bar::priv()
Bar::priv()
Foo::spriv()
Bar::spriv()
Bar::priv()
T::tp in V
P
Bar2::priv()
Bar2::priv()
Bar2::priv()
bool(true)
