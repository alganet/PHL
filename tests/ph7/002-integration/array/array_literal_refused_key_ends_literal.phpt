--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal ends at the first pair whose key is refused
--FILE--
<?php
/* An array literal ends at the first pair whose key is refused: one TypeError,
 * which a catch takes, and no second one from a later bad key escaping it. */
$arr = []; $obj = new stdClass;
foreach ([[$obj, $arr], [$arr, $obj], [$obj, $obj]] as [$x, $y]) {
    try { $a = ['k' => 1, $x => 2, $y => 3, 'z' => 4]; var_dump($a); }
    catch (TypeError $e) { echo "caught: ", $e->getMessage(), "\n"; }
}
function f($x, $y) { return ['a' => 1, $x => 2, $y => 3]; }
try { f($obj, $arr); } catch (TypeError $e) { echo "caught in caller: ", $e->getMessage(), "\n"; }
function g($x) { try { return [$x => 1, $x => 2]; } catch (TypeError $e) { return 'caught in g'; } }
var_dump(g($arr));
echo "end\n";
--EXPECT--
caught: Cannot access offset of type stdClass on array
caught: Cannot access offset of type array on array
caught: Cannot access offset of type stdClass on array
caught in caller: Cannot access offset of type stdClass on array
string(11) "caught in g"
end
