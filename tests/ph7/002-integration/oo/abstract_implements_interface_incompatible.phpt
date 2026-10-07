--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract method implementing an interface's is checked against it
--DESCRIPTION--
php checks an implementation against the interface's declaration whether
or not the implementation has a body: an abstract class re-declaring the
method abstractly still owes the interface a compatible signature.
--FILE--
<?php
interface AbsImplI {
    function f(): string;
}
abstract class AbsImplOk implements AbsImplI {
    abstract function f(): string;
}
abstract class AbsImplBad implements AbsImplI {
    abstract function f(): int;
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of AbsImplBad::f(): int must be compatible with AbsImplI::f(): string in %s on line 9%A