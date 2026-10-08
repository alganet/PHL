--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A qualified alias of a method its trait does not declare is refused
--DESCRIPTION--
A hooked property of that name is not a method.
--FILE--
<?php
trait TaqA { public $x { get => 1; } }
class TaqC {
    use TaqA { TaqA::x as y; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  An alias was defined for TaqA::x but this method does not exist in %s on line 3%A
