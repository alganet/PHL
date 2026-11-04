--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_merge refuses a total past the hash table limit
--INI--
memory_limit=256M
--FILE--
<?php
// array_merge() screens every argument and sums their sizes before merging:
// a total php's hash table cannot hold (2^30 entries) is refused with an Error
// instead of being built, and a non-array argument is still the TypeError,
// whichever position it is in.
$chunk = range(1, 2 ** 20);
foreach ([2 ** 10 - 1, 2 ** 10] as $n) {
    try {
        $all = array_fill(0, $n, $chunk);
        echo $n, ' x 2^20: ';
        $total = 0;
        foreach ($all as $a) { $total += count($a); }
        echo $total >= 2 ** 30 ? 'too many' : 'fits', ' -> ';
        if ($total >= 2 ** 30) {
            array_merge(...$all);
            echo "merged\n";
        } else {
            echo "skipped\n";
        }
    } catch (Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
try {
    array_merge(...array_fill(0, 2 ** 10, $chunk), ...[5]);
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
var_dump(array_merge([1, 2], ['a' => 3], [4]));
--EXPECT--
1023 x 2^20: fits -> skipped
1024 x 2^20: too many -> Error: The total number of elements must be lower than 1073741824
TypeError: array_merge(): Argument #1025 must be of type array, int given
array(4) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  ["a"]=>
  int(3)
  [2]=>
  int(4)
}
