--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method is checked against an inherited abstract one
--DESCRIPTION--
php words it with the inherited method as the child and the trait as the parent.
--FILE--
<?php
trait TriT {
    abstract function f(int $a);
}
abstract class TriP {
    abstract function f(string $a);
}
abstract class TriC extends TriP {
    use TriT;
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TriP::f(string $a) must be compatible with TriT::f(int $a) in %s on line 6%A
