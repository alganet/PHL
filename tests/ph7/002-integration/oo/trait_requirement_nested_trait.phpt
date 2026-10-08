--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A requirement flattened through another trait is named after the trait the class used
--DESCRIPTION--

--FILE--
<?php
trait TrnI {
    abstract function f(int $a);
}
trait TrnO {
    use TrnI;
}
class TrnC {
    use TrnO;
    function f(string $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TrnC::f(string $a) must be compatible with TrnO::f(int $a) in %s on line 10%A
