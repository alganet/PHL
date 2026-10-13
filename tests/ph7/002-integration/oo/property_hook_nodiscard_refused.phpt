--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\NoDiscard] on a property hook is refused
--DESCRIPTION--
A hook's value is the property's, which php will not mark: "#[\NoDiscard] is not
supported for property hooks", at compile time.
--FILE--
<?php
class PhnC { public $x { #[\NoDiscard] get => 1; } }
echo "unreached\n";
?>
--EXPECTF--
%A#[\NoDiscard] is not supported for property hooks in %s on line 2%A
