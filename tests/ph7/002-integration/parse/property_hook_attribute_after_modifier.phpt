--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute written after a property hook's modifier is a parse error at the #[
--FILE--
<?php
#[Attribute] class Q {}
echo "never\n";
class K {
    public $x {
        final
        #[Q]
        get => 1;
    }
}
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "#[", expecting identifier in %s on line 7
