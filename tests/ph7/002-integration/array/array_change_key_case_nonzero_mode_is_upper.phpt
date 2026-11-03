--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_change_key_case() treats every case but CASE_LOWER as upper
--FILE--
<?php
$a = ['Ab' => 1, 'cD' => 2, 5 => 3];
foreach ([CASE_LOWER, CASE_UPPER, 2, -1, 7] as $mode) {
    echo $mode, ': ', json_encode(array_change_key_case($a, $mode)), "\n";
}
echo json_encode(array_change_key_case(['x' => 1, 'X' => 2], 3)), "\n";
--EXPECT--
0: {"ab":1,"cd":2,"5":3}
1: {"AB":1,"CD":2,"5":3}
2: {"AB":1,"CD":2,"5":3}
-1: {"AB":1,"CD":2,"5":3}
7: {"AB":1,"CD":2,"5":3}
{"X":2}
