--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_splice() inserts into an array holding PHP_INT_MAX, renumbering as for any other
--FILE--
<?php
$cases = [
    [[PHP_INT_MAX => 1], 1, 0, [2]],
    [[PHP_INT_MAX => 1], 0, 0, ["a", "b"]],
    [[5 => 'x', 'k' => 'y', PHP_INT_MAX => 'z'], 1, 1, ['r1', 'r2']],
    [[PHP_INT_MAX - 1 => 'a', PHP_INT_MAX => 'b'], -1, 1, 'scalar'],
];
foreach ($cases as [$a, $offset, $length, $replacement]) {
    $removed = array_splice($a, $offset, $length, $replacement);
    echo json_encode($a), " removed ", json_encode($removed), "\n";
    $a[] = "next";
    echo json_encode(array_keys($a)), "\n";
}
?>
--EXPECT--
[1,2] removed []
[0,1,2]
["a","b",1] removed []
[0,1,2,3]
["x","r1","r2","z"] removed {"k":"y"}
[0,1,2,3,4]
["a","scalar"] removed ["b"]
[0,1,2]
