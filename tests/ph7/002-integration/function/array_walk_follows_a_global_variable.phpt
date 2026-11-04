--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk follows a global variable a callback reassigns
--FILE--
<?php
// array_walk() follows the variable it was handed after every element, and a
// GLOBAL variable is one it follows too: a callback reassigning it -- through
// `global` or $GLOBALS -- moves the walk onto the new value, or ends it with
// the TypeError when that value is no longer an array or object. A callback
// that unsets the global leaves the walk on the array it was handed.
$array = [1, 2, 3];
array_walk($array, function ($v) { echo $v, ' '; if ($v == 2) { global $array; $array = [4, 5]; } });
echo "| ", json_encode($array), "\n";
$array = [1, 2, 3];
array_walk($array, function ($v) { echo $v, ' '; if ($v == 2) { $GLOBALS['array'] = [4, 5]; } });
echo "| ", json_encode($array), "\n";
$array = [1, 2, 3];
try {
    array_walk($array, function ($v) { echo $v, ' '; if ($v == 2) { global $array; $array = 'text'; } });
} catch (TypeError $e) {
    echo $e->getMessage();
}
echo "\n";
$array = [1, 2, 3];
array_walk($array, function ($v) { echo $v, ' '; if ($v == 1) { unset($GLOBALS['array']); $GLOBALS['other'] = [7, 8]; } });
echo "| ", isset($array) ? 'set' : 'unset', "\n";
$array = ['a' => [1, 2], 'b' => 3];
array_walk_recursive($array, function ($v) { echo $v, ' '; if ($v == 1) { $GLOBALS['array'] = [5, [6]]; } });
echo "\n";
--EXPECT--
1 2 4 5 | [4,5]
1 2 4 5 | [4,5]
1 2 Iterated value is no longer an array or object
1 2 3 | unset
1 2 5 6 
