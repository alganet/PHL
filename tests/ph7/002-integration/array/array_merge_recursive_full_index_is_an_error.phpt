--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_merge_recursive() appending past a full index throws php's Error, not a memory error
--FILE--
<?php
foreach ([
    ['k' => 5],
    ['k' => "str"],
    ['k' => [5]],
] as $second) {
    try {
        array_merge_recursive(['k' => [PHP_INT_MAX => 1]], $second);
        echo "merged\n";
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
echo "still running\n";
?>
--EXPECT--
Error: Cannot add element to the array as the next element is already occupied
Error: Cannot add element to the array as the next element is already occupied
Error: Cannot add element to the array as the next element is already occupied
still running
