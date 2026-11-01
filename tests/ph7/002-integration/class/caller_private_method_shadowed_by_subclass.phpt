--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Code in a class reaches its own private method on a subclass instance that redeclares it
--FILE--
<?php
trait Greets {
    private function greet() { return __CLASS__ . " greets for " . static::class; }
}
class Base {
    use Greets;
    private function plain() { return "Base::plain"; }
    function direct() { return $this->greet(); }
    function callback() { return call_user_func([$this, 'greet']); }
    function firstClass() { return $this->greet(...)(); }
    function callable() { return is_callable([$this, 'greet']); }
    function plainCallback() { return call_user_func([$this, 'plain']); }
    function other(object $o) { return $o->plain(); }
}
class Child extends Base {
    use Greets;
    private function plain() { return "Child::plain"; }
}
class Stranger {
    private function plain() { return "Stranger::plain"; }
}
$child = new Child;
var_dump($child->direct(), $child->callback(), $child->firstClass(), $child->callable());
var_dump($child->plainCallback());
try {
    var_dump((new Base)->other(new Stranger));
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
try {
    $child->greet();
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
string(21) "Base greets for Child"
string(21) "Base greets for Child"
string(21) "Base greets for Child"
bool(true)
string(11) "Base::plain"
Call to private method Stranger::plain() from scope Base
Call to private method Child::greet() from global scope
