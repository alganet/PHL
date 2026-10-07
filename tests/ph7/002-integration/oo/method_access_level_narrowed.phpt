--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override may not narrow a public method
--DESCRIPTION--
The access level of an override may only widen.
--FILE--
<?php
class MalA {
    public function f() {}
}
class MalB extends MalA {
    protected function f() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Access level to MalB::f() must be public (as in class MalA) in %s on line 6%A
