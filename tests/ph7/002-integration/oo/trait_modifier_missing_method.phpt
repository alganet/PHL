--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A visibility change of a method no trait declares is refused
--DESCRIPTION--
Without an alias name php words it as a modifier change, ending in its own "Error".
--FILE--
<?php
trait TmmA { function f() {} }
class TmmC {
    use TmmA { f as private; x as protected; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  The modifiers of the trait method x() are changed, but this method does not exist. Error in %s on line 3%A
