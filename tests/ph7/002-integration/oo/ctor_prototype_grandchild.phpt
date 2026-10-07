--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A grandchild constructor is checked against the abstract prototype
--DESCRIPTION--
A concrete constructor between them does not exempt the grandchild: it inherits the prototype.
--FILE--
<?php
abstract class CpgA {
    abstract function __construct(int $a);
}
class CpgB extends CpgA {
    function __construct(int $a) {}
}
class CpgC extends CpgB {
    function __construct() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of CpgC::__construct() must be compatible with CpgA::__construct(int $a) in %s on line 9%A
