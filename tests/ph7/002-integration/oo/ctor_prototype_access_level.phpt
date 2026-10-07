--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constructor keeps its parent's access level, named after the prototype
--DESCRIPTION--
The level comes from the direct parent's constructor; the sentence names the class of the abstract prototype.
--FILE--
<?php
abstract class CplA {
    abstract protected function __construct(int $a);
}
class CplB extends CplA {
    public function __construct(int $a) {}
}
class CplC extends CplB {
    protected function __construct(int $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Access level to CplC::__construct() must be public (as in class CplA) in %s on line 9%A
