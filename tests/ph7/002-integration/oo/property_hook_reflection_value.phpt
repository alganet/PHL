--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty's value doors run a property's hooks; its raw doors read and write the backing store
--FILE--
<?php
declare(strict_types=1);
// getValue()/setValue() take the same doors `$o->p` and `$o->p = v` do, so
// a get or set hook runs -- the subclass's, when it redeclares the property.
// getRawValue()/setRawValue() reach past a hook to the backing store, which
// a VIRTUAL property has none of. The hook is called by an internal
// function: the value binds weakly under strict_types, and a refusal names
// no call site.
class A {
    public int $b = 1 { get => $this->b * 10; set => $value + 1; }
    public int $v { get => 42; }
    public int $vs { get => 7; set { echo "vs set $value\n"; } }
    public int $w { set { echo "w set $value\n"; } }
    private int $p = 3 { get => $this->p + 100; }
    public int $go = 5 { get => $this->go * 2; }
    public int $so = 5 { set { echo "so set $value\n"; $this->so = $value; } }
    public int $t { get { throw new Exception("get threw"); } set { throw new Exception("set threw"); } }
}
class B extends A { public int $go = 5 { get => $this->go * 3; } }
function t(string $label, Closure $f) {
    echo $label, ": ";
    try { var_dump($f()); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
$a = new A;
$r = fn(string $n) => new ReflectionProperty(A::class, $n);
foreach (['b', 'v', 'vs', 'p', 'go', 'so', 'w', 't'] as $n) {
    t("$n getValue", fn() => $r($n)->getValue($a));
}
foreach (['b', 'v', 'vs', 'p', 'go', 'so', 'w'] as $n) {
    t("$n setValue", fn() => $r($n)->setValue($a, 9));
    t("$n getRawValue", fn() => $r($n)->getRawValue($a));
}
t("t setValue", fn() => $r('t')->setValue($a, 1));
foreach (['v', 'vs', 'w', 'b'] as $n) {
    t("$n setRawValue", fn() => $r($n)->setRawValue($a, 3));
    t("$n setRawValueWithoutLazyInitialization",
        fn() => $r($n)->setRawValueWithoutLazyInitialization($a, 4));
    t("$n isInitialized", fn() => $r($n)->isInitialized($a));
}
t("b getRawValue", fn() => $r('b')->getRawValue($a));
t("b setValue string", fn() => $r('b')->setValue($a, "5"));
t("b getRawValue", fn() => $r('b')->getRawValue($a));
t("b setValue refused", fn() => $r('b')->setValue($a, "x"));
t("b setRawValue refused", fn() => $r('b')->setRawValue($a, "x"));
$b = new B;
t("B through A", fn() => $r('go')->getValue($b));
t("B through B", fn() => (new ReflectionProperty(B::class, 'go'))->getValue($b));
--EXPECT--
b getValue: int(10)
v getValue: int(42)
vs getValue: int(7)
p getValue: int(103)
go getValue: int(10)
so getValue: int(5)
w getValue: Error: Property A::$w is write-only
t getValue: Exception: get threw
b setValue: NULL
b getRawValue: int(10)
v setValue: Error: Property A::$v is read-only
v getRawValue: Error: Must not read from virtual property A::$v
vs setValue: vs set 9
NULL
vs getRawValue: Error: Must not read from virtual property A::$vs
p setValue: NULL
p getRawValue: int(9)
go setValue: NULL
go getRawValue: int(9)
so setValue: so set 9
NULL
so getRawValue: int(9)
w setValue: w set 9
NULL
w getRawValue: Error: Property A::$w is write-only
t setValue: Exception: set threw
v setRawValue: Error: Property A::$v is read-only
v setRawValueWithoutLazyInitialization: ReflectionException: Can not use setRawValueWithoutLazyInitialization on virtual property A::$v
v isInitialized: bool(true)
vs setRawValue: Error: Must not write to virtual property A::$vs
vs setRawValueWithoutLazyInitialization: ReflectionException: Can not use setRawValueWithoutLazyInitialization on virtual property A::$vs
vs isInitialized: bool(true)
w setRawValue: Error: Must not write to virtual property A::$w
w setRawValueWithoutLazyInitialization: ReflectionException: Can not use setRawValueWithoutLazyInitialization on virtual property A::$w
w isInitialized: bool(true)
b setRawValue: NULL
b setRawValueWithoutLazyInitialization: NULL
b isInitialized: bool(true)
b getRawValue: int(4)
b setValue string: NULL
b getRawValue: int(6)
b setValue refused: TypeError: A::$b::set(): Argument #1 ($value) must be of type int, string given
b setRawValue refused: TypeError: Cannot assign string to property A::$b of type int
B through A: int(15)
B through B: int(15)
