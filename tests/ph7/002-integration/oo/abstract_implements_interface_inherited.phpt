--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract method a parent or a trait supplies is checked against the interface
--DESCRIPTION--
The class owing the interface need not declare the method itself: an
abstract one it inherits, or composes from a trait, is the implementation
php checks; a trait's is named as the composing class's.
--FILE--
<?php
interface AbsInhI {
    function f(): string;
}
abstract class AbsInhA {
    abstract function f(): string;
}
abstract class AbsInhB extends AbsInhA implements AbsInhI {}
class AbsInhC extends AbsInhB {
    function f(): string { return "inherited ok"; }
}
trait AbsInhT {
    abstract function f(): int;
}
abstract class AbsInhD implements AbsInhI {
    use AbsInhT;
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of AbsInhD::f(): int must be compatible with AbsInhI::f(): string in %s on line 13%A