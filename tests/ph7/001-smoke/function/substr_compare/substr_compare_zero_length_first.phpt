--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
substr_compare() answers 0 for a zero $length before it checks $offset, as php does
--FILE--
<?php
/* php parses every argument, then checks $length before $offset: a length of 0
 * answers 0 whatever the offset, even one past the end, where any other length
 * is the offset's ValueError. Only the SIGN of a non-zero answer is pinned --
 * its size is the C library's memcmp(), which varies with the CPU. */
$scSign = fn ($v) => is_int($v) ? ($v <=> 0) : $v;
foreach ([['abcde', 'BC', 6, 0], ['abcde', 'BC', 6, 1], ['', 'a', 1, 0], ['ab', '', 5, 0], ['abc', 'abcdef', 1, null], ['abcde', 'BC', 1, 2, true],
          ['abcde', 'bd', -4, 2], ['abc', 'b', 9, 'x'], ['abc', 'b', 1, -1]] as $scArgs) {
    try { $scR = $scSign(substr_compare(...$scArgs)); } catch (Throwable $scE) { $scR = get_class($scE) . ': ' . $scE->getMessage(); }
    echo json_encode($scArgs), ' ', var_export($scR, true), "\n";
}
?>
--EXPECT--
["abcde","BC",6,0] 0
["abcde","BC",6,1] 'ValueError: substr_compare(): Argument #3 ($offset) must be contained in argument #1 ($haystack)'
["","a",1,0] 0
["ab","",5,0] 0
["abc","abcdef",1,null] 1
["abcde","BC",1,2,true] 0
["abcde","bd",-4,2] -1
["abc","b",9,"x"] 'TypeError: substr_compare(): Argument #4 ($length) must be of type ?int, string given'
["abc","b",1,-1] 'ValueError: substr_compare(): Argument #4 ($length) must be greater than or equal to 0'
