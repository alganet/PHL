--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The cycle collector reaches a cycle through a lazy object's initializer or real instance
--FILE--
<?php
class Canary {
    public $value;
    function __construct(public string $tag) {}
    function __destruct() { echo "canary ", $this->tag, " destructed\n"; }
}
class C { public $a; }
$r = new ReflectionClass(C::class);

function cycle($r, string $kind) {
    $canary = new Canary($kind);
    $make = $kind === 'ghost' ? 'newLazyGhost' : 'newLazyProxy';
    // the initializer captures the canary, which holds the lazy object: a cycle
    // through the lazy object's own record
    $obj = $r->$make(function () use ($canary) { return new C; });
    $canary->value = $obj;
    $canary = null;
    $obj = null;
    echo "collected ", gc_collect_cycles() > 0 ? "some" : "none", "\n";
}
cycle($r, 'ghost');
cycle($r, 'proxy');

// an initialized proxy's real instance holding the proxy back
$p = $r->newLazyProxy(function ($proxy) { $c = new C; $c->a = $proxy; return $c; });
$p->a;
$id = spl_object_id($p);
$p = null;
echo "collected ", gc_collect_cycles() > 0 ? "some" : "none", "\n";
echo "end\n";

--EXPECT--
collected canary ghost destructed
some
collected canary proxy destructed
some
collected some
end
