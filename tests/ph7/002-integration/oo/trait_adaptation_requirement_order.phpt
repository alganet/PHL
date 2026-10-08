--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait listed first with an abstract method does not hide a later trait's implementation
--DESCRIPTION--
Unqualified as rules name the trait's method, never the class body's, and a visibility rule leaves a class-body method alone.
--FILE--
<?php
trait TaoT {
    abstract function f(int $a);
}
trait TaoU {
    function f(int $a) { return "U::f"; }
    function h() { return "U::h"; }
}
class TaoC {
    use TaoT, TaoU { h as g; }
}
echo (new TaoC)->f(1), " ", (new TaoC)->g(), "\n";

trait TaoV {
    function f() { return "V"; }
}
class TaoD {
    use TaoV { f as g; f as protected; }
    private function f() { return "D"; }
    function call() { return $this->f(); }
}
$d = new TaoD;
echo $d->g(), " ", $d->call(), "\n";
var_dump((new ReflectionMethod("TaoD", "f"))->isPrivate());

trait TaoA {
    function f() { return "A"; }
}
trait TaoB {
    function f() { return "B"; }
}
class TaoE {
    use TaoA, TaoB { TaoA::f insteadof TaoB; TaoB::f as protected; TaoB::f as g; }
}
var_dump((new ReflectionMethod("TaoE", "f"))->isPublic());
echo (new TaoE)->f(), (new TaoE)->g(), "\n";
?>
--EXPECT--
U::f U::h
V D
bool(true)
bool(true)
AB
