--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract constructor is checked against the class's own
--DESCRIPTION--
The class's own constructor answers the requirement, and php judges it against it like any override.
--FILE--
<?php
trait TrcT {
    abstract function __construct(int $a);
}
class TrcC {
    use TrcT;
    function __construct() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TrcC::__construct() must be compatible with TrcT::__construct(int $a) in %s on line 7%A
