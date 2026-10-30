--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw in a static initializer followed by another statement compiles
--FILE--
<?php
function f() { static $s = throw new Exception("never"); return null; }
function g(int ...$a): ?int { static $s = throw new Exception("never"); global $x; return null; }
function h($a) { static $n = 1, $s = $n ?: throw new Exception("not taken"); echo "h $s\n"; return $a; }
var_dump(h(2), h(3));
$k = function () { static $s = 2 > 1 ? 4 : throw new Exception("not taken"); echo "k $s\n"; };
$k();
echo "done\n";
?>
--EXPECT--
h 1
h 1
int(2)
int(3)
k 4
done
