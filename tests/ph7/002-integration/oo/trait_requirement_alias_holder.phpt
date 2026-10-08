--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait method answering a requirement through an alias is named by the alias
--DESCRIPTION--
php's copy of an aliased trait method carries the alias as its name, so the requirement's fatal names the holder by it, as spelled in the rule.
--FILE--
<?php
trait TraAhT {
    abstract function g(int $a);
}
trait TraAhU {
    function h(string $a) {}
}
class TraAhC {
    use TraAhT, TraAhU { TraAhU::h as G; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TraAhC::G(string $a) must be compatible with TraAhT::g(int $a) in %s on line 6%A
