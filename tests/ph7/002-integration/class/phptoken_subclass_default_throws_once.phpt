--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PhpToken::tokenize() on a subclass whose property default throws ends with that one throw
--FILE--
<?php
class T1 extends PhpToken { public $extra = UNKNOWN; }
try { var_dump(T1::tokenize("<?php foo")); } catch (Error $e) { echo "caught: ", $e->getMessage(), "\n"; }
echo "after\n";
abstract class T2 extends PhpToken {}
try { var_dump(T2::tokenize("<?php foo")); } catch (Error $e) { echo "caught: ", $e->getMessage(), "\n"; }
class T3 { public $x = UNKNOWN2; }
try { $r = new ReflectionClass('T3'); $r->newInstanceWithoutConstructor(); } catch (Error $e) { echo "caught: ", $e->getMessage(), "\n"; }
$n = 0;
class T4 extends PhpToken { public $x = UNKNOWN3; }
try { T4::tokenize("<?php if (\$a) { echo 'x', \"y\$z\"; } ?>\nhtml <?= 1 ?>\n<?php /* c */ foo(1, 2, 3);"); } catch (Error $e) { echo "caught4: ", $e->getMessage(), "\n"; }
class T5 extends PhpToken { public $x = 5; }
echo count(T5::tokenize("<?php if (\$a) { echo 'x'; } ?>\nhtml")), "\n";
echo "end\n";
--EXPECT--
caught: Undefined constant "UNKNOWN"
after
caught: Cannot instantiate abstract class T2
caught: Undefined constant "UNKNOWN2"
caught4: Undefined constant "UNKNOWN3"
18
end
