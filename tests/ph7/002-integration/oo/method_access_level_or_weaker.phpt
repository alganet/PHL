--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override of a protected method may not be private
--DESCRIPTION--
Below public, php's sentence adds "or weaker".
--FILE--
<?php
class MawA {
    protected function f() {}
}
class MawB extends MawA {
    private function f() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Access level to MawB::f() must be protected (as in class MawA) or weaker in %s on line 6%A
