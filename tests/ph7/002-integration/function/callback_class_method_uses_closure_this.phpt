--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A callback naming a method through its class runs on a closure's $this
--FILE--
<?php
class T {
    public function m2() { echo isset($this) ? "this:" . get_class($this) : "no this", "\n"; }
    public function run() {
        call_user_func('T::m2');
        call_user_func(['T', 'm2']);
        (fn() => call_user_func('T::m2'))();
        (fn() => call_user_func(['T', 'm2']))();
        (function () { call_user_func('T::m2'); })();
        (function () { call_user_func(['T', 'm2']); })();
        (fn() => array_map('T::m2', [1]))();
        (fn() => T::m2())();
        (function () { T::m2(); })();
    }
}
(new T)->run();

class T3 {
    public function who() { echo get_class($this), " static=", static::class, "\n"; }
    public static function st() { echo "st static=", static::class, "\n"; }
}
class S3 extends T3 {
    public function run() {
        call_user_func('T3::who'); call_user_func(['T3', 'who']); 
        (fn() => call_user_func(['T3', 'who']))();
        call_user_func('T3::st'); (fn() => call_user_func('T3::st'))();
        array_map([$this, 'who'], [1]);
        $a = [2, 1]; usort($a, function ($x, $y) { call_user_func('T3::who'); return $x <=> $y; });
    }
}
class U3 { function run() { try { call_user_func('T3::who'); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; } } }
(new S3)->run();
(new U3)->run();
--EXPECT--
this:T
this:T
this:T
this:T
this:T
this:T
this:T
this:T
this:T
S3 static=S3
S3 static=S3
S3 static=S3
st static=S3
st static=S3
S3 static=S3
S3 static=S3
TypeError: call_user_func(): Argument #1 ($callback) must be a valid callback, non-static method T3::who() cannot be called statically
