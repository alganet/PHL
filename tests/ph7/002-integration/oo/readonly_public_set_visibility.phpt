--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An explicit public(set) on a public readonly property is no protected(set): any scope may initialize it
--FILE--
<?php
class A {
    public public(set) readonly int $a;
    public readonly int $b;
    public protected(set) readonly int $c;
    public private(set) readonly int $d;
    protected readonly int $e;
    public function __construct(public public(set) readonly int $p = 0) {}
}
class B extends A { function w($n, $v) { try { $this->$n = $v; echo "B wrote $n\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } } }
foreach (['a','b','c','d','e','p'] as $n) {
    $r = new ReflectionProperty('A', $n);
    echo $n, ' ', $r->getModifiers(), ' ', var_export($r->isProtectedSet(), true), ' ', var_export($r->isPrivateSet(), true), ' ', var_export($r->isPublic(), true), "\n";
}
foreach (['a','b','p'] as $n) {
    $o = new A;
    try { if ($n == 'p') { $o = (new ReflectionClass('A'))->newInstanceWithoutConstructor(); } $o->$n = 5; echo "global wrote $n: ", $o->$n, "\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    try { $o->$n = 6; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    $o2 = (new ReflectionClass('A'))->newInstanceWithoutConstructor();
    try { unset($o2->$n); echo "unset $n ok\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
(new B)->w('a', 1); (new B)->w('b', 1);
echo (string) new ReflectionProperty('A', 'a');
echo (string) new ReflectionProperty('A', 'b');

?>
--EXPECT--
a 129 false false true
b 2177 true false true
c 2177 true false true
d 4257 false true true
e 130 false false false
p 129 false false true
global wrote a: 5
Error: Cannot modify readonly property A::$a
unset a ok
Error: Cannot modify protected(set) readonly property A::$b from global scope
Error: Cannot modify protected(set) readonly property A::$b from global scope
Error: Cannot unset protected(set) readonly property A::$b from global scope
global wrote p: 5
Error: Cannot modify readonly property A::$p
unset p ok
B wrote a
B wrote b
Property [ public readonly int $a ]
Property [ public protected(set) readonly int $b ]
