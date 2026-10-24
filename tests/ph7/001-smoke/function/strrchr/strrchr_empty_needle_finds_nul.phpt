--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strrchr() with an empty needle looks for the last NUL byte, its terminator, as php does
--FILE--
<?php
/* strrchr() takes the needle's first character, and an EMPTY needle's first
 * character is its terminating NUL: php looks for the last NUL byte. */
foreach ([["a\0b\0c", ''], ["a\0b", ''], ['abc', ''], ['', ''], ["a\0b\0c", "\0x"], ['a/b/c', '/']] as [$srcH, $srcN]) {
    echo json_encode([$srcH, $srcN]), ' => ', json_encode(strrchr($srcH, $srcN)), ' ', json_encode(strrchr($srcH, $srcN, true)), "\n";
}
?>
--EXPECT--
["a\u0000b\u0000c",""] => "\u0000c" "a\u0000b"
["a\u0000b",""] => "\u0000b" "a"
["abc",""] => false false
["",""] => false false
["a\u0000b\u0000c","\u0000x"] => "\u0000c" "a\u0000b"
["a\/b\/c","\/"] => "\/c" "a\/b"
