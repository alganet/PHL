--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The incompatible-declaration fatal prints no default for an optional parameter ahead of a required one
--DESCRIPTION--
php prints a parameter's default only past the declaration's last REQUIRED
parameter: one declared optional ahead of a required one is required, and is
printed as such -- on both sides of the sentence -- while an optional one after
it keeps its default.
--FILE--
<?php
class DorP {
    public function f($a = 1, string $b, $c = 2) {}
}
class DorC extends DorP {
    public function f(?int $x = 5, array $y = [], $z, ...$rest) {}
}
echo "unreached\n";
?>
--EXPECTF--
%ADeclaration of DorC::f(?int $x, array $y, $z, ...$rest) must be compatible with DorP::f($a, string $b, $c = 2)%A
