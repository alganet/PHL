--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An inherited concrete method may not be made abstract
--DESCRIPTION--
An abstract restatement of a concrete parent method is refused, constructors included.
--FILE--
<?php
class MacA {
    function __construct() {}
}
abstract class MacB extends MacA {
    abstract function __construct();
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make non abstract method MacA::__construct() abstract in class MacB in %s on line 6%A
