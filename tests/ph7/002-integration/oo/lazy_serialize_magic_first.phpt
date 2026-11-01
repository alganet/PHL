--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
serialize() calls a lazy object __serialize without initializing it first
--FILE--
<?php
class S { public int $a = 0; public function __serialize(): array { echo "serialize\n"; return ['a' => $this->a]; } public function __unserialize(array $d): void { $this->a = $d['a']; } }
class Q { public int $a = 0; public function __serialize(): array { echo "serialize\n"; return []; } public function __unserialize(array $d): void {} }
class P { public int $a = 0; }
$r = new ReflectionClass(S::class);
$g = $r->newLazyGhost(function ($o) { echo "init S\n"; $o->a = 5; });
echo serialize($g), "\n";
$rq = new ReflectionClass(Q::class);
$q = $rq->newLazyGhost(function ($o) { echo "init Q\n"; });
echo serialize($q), "\n";
var_dump($rq->isUninitializedLazyObject($q));
$p = (new ReflectionClass(P::class))->newLazyGhost(function ($o) { echo "init P\n"; $o->a = 7; });
echo serialize($p), "\n";
$x = $rq->newLazyProxy(function () { echo "init Qp\n"; return new Q; });
echo serialize($x), "\n";
var_dump($rq->isUninitializedLazyObject($x));
--EXPECT--
serialize
init S
O:1:"S":1:{s:1:"a";i:5;}
serialize
O:1:"Q":0:{}
bool(true)
init P
O:1:"P":1:{s:1:"a";i:7;}
serialize
O:1:"Q":0:{}
bool(true)
