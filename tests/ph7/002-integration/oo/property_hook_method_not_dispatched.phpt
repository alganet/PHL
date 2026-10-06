--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's hidden method is not dispatched by its name
--FILE--
<?php
// A property hook is no method in php: calling the engine's hidden name for it
// is an undefined method, or the catch-all's. Only `parent::$p::get()` reaches it.
class A { public int $p = 1 { get => $this->p * 10; set => $value + 1; } }
class B extends A {
    public int $p { get => parent::$p::get() + 5; set { parent::$p::set($value * 2); } }
    function viaParent() { return parent::__phl_hook_get_p(); }
    function viaSelf() { return self::__phl_hook_get_p(); }
    function viaThis() { return $this->__phl_hook_get_p(); }
}
class M {
    public int $p { get => 7; }
    function __call($n, $a) { return "__call($n)"; }
    static function __callStatic($n, $a) { return "__callStatic($n)"; }
    function inside() { return [self::__phl_hook_get_p(), static::__phl_hook_get_p(), [$this, '__phl_hook_get_p']()]; }
}
$o = new A;
$b = new B;
$b->p = 3;
$m = '__phl_hook_get_p';
$cases = [
    fn() => $o->__phl_hook_get_p(),
    fn() => $o->$m(),
    fn() => $o->{'__PHL_HOOK_GET_P'}(),
    fn() => [$o, '__phl_hook_get_p'](),
    fn() => 'A::__phl_hook_get_p'(),
    fn() => A::__phl_hook_get_p(),
    fn() => ($o->__phl_hook_get_p(...))(),
    fn() => call_user_func([$o, '__phl_hook_get_p']),
    fn() => (new M)->__phl_hook_get_p(),
    fn() => (new M)->$m(),
    fn() => [new M, '__phl_hook_get_p'](),
    fn() => call_user_func([new M, '__phl_hook_get_p']),
    fn() => call_user_func('M::__phl_hook_get_p'),
    fn() => M::__phl_hook_get_p(),
    fn() => M::$m(),
    fn() => (new M)->inside(),
    fn() => ((new M)->__phl_hook_get_p(...))(),
    fn() => (M::__phl_hook_get_p(...))(),
    fn() => Closure::fromCallable([new M, '__phl_hook_get_p'])(),
    fn() => array_map([new M, '__phl_hook_get_p'], [1]),
    fn() => $b->p,
    fn() => $b->viaParent(),
    fn() => $b->viaSelf(),
    fn() => $b->viaThis(),
    fn() => (new ReflectionProperty('M', 'p'))->getHook(PropertyHookType::Get)->getClosure(new M)(),
];
foreach ($cases as $i => $f) {
    echo $i, ': ';
    try {
        echo json_encode($f()), "\n";
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
--EXPECT--
0: Error: Call to undefined method A::__phl_hook_get_p()
1: Error: Call to undefined method A::__phl_hook_get_p()
2: Error: Call to undefined method A::__PHL_HOOK_GET_P()
3: Error: Call to undefined method A::__phl_hook_get_p()
4: Error: Call to undefined method A::__phl_hook_get_p()
5: Error: Call to undefined method A::__phl_hook_get_p()
6: Error: Call to undefined method A::__phl_hook_get_p()
7: TypeError: call_user_func(): Argument #1 ($callback) must be a valid callback, class A does not have a method "__phl_hook_get_p"
8: "__call(__phl_hook_get_p)"
9: "__call(__phl_hook_get_p)"
10: "__call(__phl_hook_get_p)"
11: "__call(__phl_hook_get_p)"
12: "__callStatic(__phl_hook_get_p)"
13: "__callStatic(__phl_hook_get_p)"
14: "__callStatic(__phl_hook_get_p)"
15: ["__call(__phl_hook_get_p)","__call(__phl_hook_get_p)","__call(__phl_hook_get_p)"]
16: "__call(__phl_hook_get_p)"
17: "__callStatic(__phl_hook_get_p)"
18: "__call(__phl_hook_get_p)"
19: ["__call(__phl_hook_get_p)"]
20: 75
21: Error: Call to undefined method A::__phl_hook_get_p()
22: Error: Call to undefined method B::__phl_hook_get_p()
23: Error: Call to undefined method B::__phl_hook_get_p()
24: 7
