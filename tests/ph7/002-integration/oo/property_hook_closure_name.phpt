--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a closure written inside a property hook is named after the hook, not the engine's method
--FILE--
<?php
trait T {
    public $t {
        get {
            $f = function () { return __FUNCTION__ . '|' . __METHOD__; };
            echo (new ReflectionFunction($f))->getName(), ' ', $f(), "\n";
            return 1;
        }
    }
}
class C {
    use T;
    public $g {
        set {
            $f = function () { return function () {}; };
            echo (new ReflectionFunction($f))->getName(), "\n";
            echo (new ReflectionFunction($f()))->getName(), "\n";
            $a = fn() => 1;
            echo (new ReflectionFunction($a))->getName(), "\n";
            $this->g = $value;
        }
        get {
            $f = static function () { throw new Exception; };
            try { $f(); } catch (Exception $e) { echo $e->getTraceAsString(), "\n"; }
            return $this->g;
        }
    }
}
$c = new C;
$c->g = 1;
$c->g;
$c->t;
?>
--EXPECTF--
{closure:C::$g::set():15}
{closure:{closure:C::$g::set():15}:15}
{closure:C::$g::set():18}
#0 %s(24): C::{closure:C::$g::get():23}()
#1 %s(31): C->$g::get()
#2 {main}
{closure:T::$t::get():5} {closure:T::$t::get():5}|{closure:T::$t::get():5}
