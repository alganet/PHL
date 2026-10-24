--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
str_pad() with STR_PAD_BOTH puts the smaller half of the padding on the left, each side repeating the pad string from its start
--FILE--
<?php
/* php's layout: STR_PAD_BOTH gives the left side the padding's smaller half
 * (half, rounded down) and the right side the rest, and each side repeats the
 * pad string from its first byte. */
foreach ([['Alien', 10, '-='], ['', 11, '& '], ['ab', 7, 'xyz'], ['x', 8, '12'], ['', 10, 'abc'], ["a\0b", 9, "\0z"], ['abc', 4, 'xyz'], ['', 1, 'ab']] as [$spS, $spN, $spP]) {
    foreach ([STR_PAD_LEFT, STR_PAD_RIGHT, STR_PAD_BOTH] as $spT) {
        echo json_encode(str_pad($spS, $spN, $spP, $spT)), ' ';
    }
    echo "\n";
}
?>
--EXPECT--
"-=-=-Alien" "Alien-=-=-" "-=Alien-=-" 
"& & & & & &" "& & & & & &" "& & && & & " 
"xyzxyab" "abxyzxy" "xyabxyz" 
"1212121x" "x1212121" "121x1212" 
"abcabcabca" "abcabcabca" "abcababcab" 
"\u0000z\u0000z\u0000za\u0000b" "a\u0000b\u0000z\u0000z\u0000z" "\u0000z\u0000a\u0000b\u0000z\u0000" 
"xabc" "abcx" "abcx" 
"a" "a" "a" 
