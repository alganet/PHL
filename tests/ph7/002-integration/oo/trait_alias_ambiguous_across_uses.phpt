--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unqualified alias is ambiguous across every use statement of the class
--DESCRIPTION--
The traits are the class's, not the block's: a requirement in one counts as a declaration, and the message spells the method as the rule does.
--FILE--
<?php
trait TauA { abstract function f(); }
trait TauB { function f() {} }
class TauC {
    use TauA;
    use TauB { F as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  An alias was defined for method F(), which exists in both TauA and TauB. Use TauA::F or TauB::F to resolve the ambiguity in %s on line 4%A
