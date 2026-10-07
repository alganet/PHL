--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract implementation of an interface method must be public
--DESCRIPTION--
The visibility half of the interface check runs for an abstract
implementation too.
--FILE--
<?php
interface AbsVisI {
    function f();
}
abstract class AbsVisB implements AbsVisI {
    abstract protected function f();
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Access level to AbsVisB::f() must be public (as in class AbsVisI) in %s on line 6%A