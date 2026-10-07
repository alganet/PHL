--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The prototype reaches past classes that inherit the constructor
--DESCRIPTION--
A class declaring no constructor of its own passes the prototype through, and a compatible intermediate override does not replace it.
--FILE--
<?php
abstract class CpdA {
    abstract function __construct(int $a);
}
class CpdB extends CpdA {
    function __construct(int $a, $b = 1) {}
}
class CpdC extends CpdB {}
class CpdD extends CpdC {
    function __construct(string $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of CpdD::__construct(string $a) must be compatible with CpdA::__construct(int $a) in %s on line 10%A
