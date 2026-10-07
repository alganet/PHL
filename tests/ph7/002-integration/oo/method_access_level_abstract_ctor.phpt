--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract constructor binds its implementation's access level
--DESCRIPTION--
Only a concrete inherited constructor is exempt from the override rules.
--FILE--
<?php
abstract class MaaA {
    abstract public function __construct();
}
class MaaB extends MaaA {
    private function __construct() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Access level to MaaB::__construct() must be public (as in class MaaA) in %s on line 6%A
