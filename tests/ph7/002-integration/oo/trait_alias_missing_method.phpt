--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alias of a method no trait declares is refused
--DESCRIPTION--
An unqualified rule that names nothing the traits declare, with an alias name.
--FILE--
<?php
trait TamA { function f() {} }
class TamC {
    use TamA { x as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  An alias (g) was defined for method x(), but this method does not exist in %s on line 3%A
