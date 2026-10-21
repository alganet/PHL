--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The cycle collector reclaims an object held by a closure it holds
--FILE--
<?php
// A closure stored on the object it closes over -- through its bound $this, a
// by-value use() or an arrow function's capture -- is a cycle the collector
// reclaims, and the object's destructor runs when it does.
class O {
    public $cb; public $n; public $x;
    function __construct($n) { $this->n = $n; }
    function __destruct() { echo "dtor {$this->n}\n"; }
    function bindSelf() { $this->cb = function () { return $this->n; }; return $this; }
    function arrow() { $this->cb = fn() => $this->n; return $this; }
    function staticUse() { $o = $this; $this->cb = static function () use ($o) { return $o->n; }; return $this; }
}
function t($label, $f) { $f(); echo "$label: ", gc_collect_cycles(), "\n"; }
t('bound this', function () { (new O('a'))->bindSelf(); });
t('arrow fn', function () { (new O('b'))->arrow(); });
t('use', function () { $o = new O('c'); $o->cb = function () use ($o) { return $o->n; }; });
t('static use', function () { (new O('d'))->staticUse(); });
t('in an array', function () { $o = new O('e'); $o->cb = [function () use ($o) { return 1; }]; });
t('nested', function () { $o = new O('f'); $o->cb = function () use ($o) { return function () use ($o) { return $o; }; }; $o->x = ($o->cb)(); });
t('bindTo', function () { $o = new O('g'); $p = new O('h'); $p->cb = (function () { return $this->n; })->bindTo($p); $o->cb = $p; $p->x = $o; });
t('held outside', function () { global $keep; $o = new O('i'); $o->bindSelf(); $keep = $o->cb; });
echo "held: ", $keep(), "\n";
$keep = null;
echo "released: ", gc_collect_cycles(), "\n";
t('while running', function () { $o = new O('j'); $o->cb = function () use ($o) { $o = null; return gc_collect_cycles(); }; echo "inside: ", ($o->cb)(), "\n"; });
echo "end\n";
--EXPECT--
bound this: dtor a
2
arrow fn: dtor b
2
use: dtor c
2
static use: dtor d
2
in an array: dtor e
3
nested: dtor f
3
bindTo: dtor g
dtor h
3
held outside: 0
held: i
released: dtor i
2
inside: 0
while running: dtor j
2
end
