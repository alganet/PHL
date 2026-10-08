--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An aliased holder whose types cannot be resolved yet is named by the alias
--DESCRIPTION--
A pair naming a class nothing declared is settled when the class is declared; the sentence still names the holder by its alias.
--FILE--
<?php
trait TraAuT {
    abstract function g(int $a);
}
trait TraAuU {
    function h(TraAuMissing $a) {}
}
class TraAuC {
    use TraAuT, TraAuU { TraAuU::h as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TraAuC::g(TraAuMissing $a) must be compatible with TraAuT::g(int $a) in %s on line 6%A
