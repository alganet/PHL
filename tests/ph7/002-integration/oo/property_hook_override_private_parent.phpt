--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A private hooked property is not judged against a subclass's redeclaration
--DESCRIPTION--
A private parent property is independent of the subclass's property of the
same name, so neither its hooks' signatures nor its type constrain it.
--FILE--
<?php
class PhkpParent {
    private int $p { get => 1; }
}
class PhkpKid extends PhkpParent {
    private string $p { get => "x"; }
    public function kidP() { return $this->p; }
}
$k = new PhkpKid;
var_dump($k->kidP());
?>
--EXPECT--
string(1) "x"
