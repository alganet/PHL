--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Value alias taken INSIDE a by-ref foreach: the loop follows $a into the copy the write separates for it, and the alias shares the current element's reference
--FILE--
<?php
$a = [1, 2];
foreach ($a as &$v) {
    if ($v == 1) {
        $b = $a;
        $a[] = 3;
    }
    $v *= 100;
}
unset($v);
echo implode(",", $a), " | ", implode(",", $b), "\n";
?>
--EXPECT--
100,200,300 | 100,2
--CLEAN--
<?php
unset($a, $b);
