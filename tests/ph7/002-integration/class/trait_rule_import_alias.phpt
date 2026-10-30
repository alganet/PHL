--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait rule may name its trait through an import alias
--FILE--
<?php
namespace X {
    trait T { function m() { return "T"; } }
    trait S { function m() { return "S"; } }
}
namespace Y {
    use X\T as U;
    use X\S as V;
    class C { use U { U::m as x; } }
    class D { use U, V { V::m insteadof U; U::m as fromT; } }
    class E { use U { U::m as protected; } function call() { return $this->m(); } }
    $c = new C;
    $d = new D;
    echo $c->x(), " ", $d->m(), " ", $d->fromT(), " ", (new E)->call(), "\n";
    echo (new \ReflectionMethod(E::class, "m"))->isProtected() ? "protected\n" : "public\n";
}
--EXPECT--
T S T T
protected
