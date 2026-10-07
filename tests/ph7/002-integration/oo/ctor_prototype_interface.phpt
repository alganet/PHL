--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A grandchild constructor is checked against the interface's
--DESCRIPTION--
An interface constructor is the prototype of its implementation and of every override below it.
--FILE--
<?php
interface CpiI {
    function __construct(int $a);
}
abstract class CpiA implements CpiI {}
class CpiB extends CpiA {
    function __construct(int $a) {}
}
class CpiC extends CpiB {
    function __construct(string $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of CpiC::__construct(string $a) must be compatible with CpiI::__construct(int $a) in %s on line 10%A
