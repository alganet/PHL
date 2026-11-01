--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class-name callable reaches __call on the caller own $this
--FILE--
<?php
class Host {
    public function __call($name, $args) { return "__call($name) on " . get_class($this); }
    private function hidden() { return 'hidden'; }
    public function inside() {
        var_dump(is_callable('Host::missing'), is_callable(['Host', 'missing']));
        echo call_user_func('Host::missing'), "\n";
        echo call_user_func(['Host', 'other'], 1), "\n";
        echo call_user_func_array([static::class, 'third'], []), "\n";
        $fn = Closure::fromCallable(['Host', 'viaArray']);
        echo $fn(), "\n";
        try {
            Closure::fromCallable('Host::viaString');
        } catch (TypeError $e) {
            echo $e->getMessage(), "\n";
        }
    }
    public static function fromStatic() {
        var_dump(is_callable('Host::missing'));
        try {
            call_user_func('Host::missing');
        } catch (TypeError $e) {
            echo $e->getMessage(), "\n";
        }
    }
}
class Child extends Host {}
class Stranger {
    public function probe() {
        var_dump(is_callable('Host::missing'));
    }
}
(new Host)->inside();
(new Child)->inside();
Host::fromStatic();
(new Stranger)->probe();
var_dump(is_callable('Host::missing'));
--EXPECT--
bool(true)
bool(true)
__call(missing) on Host
__call(other) on Host
__call(third) on Host
__call(viaArray) on Host
Failed to create closure from callable: class Host does not have a method "viaString"
bool(true)
bool(true)
__call(missing) on Child
__call(other) on Child
__call(third) on Child
__call(viaArray) on Child
Failed to create closure from callable: class Host does not have a method "viaString"
bool(false)
call_user_func(): Argument #1 ($callback) must be a valid callback, class Host does not have a method "missing"
bool(false)
bool(false)
