--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_detect_encoding() answers a list of one encoding without scoring it
--DESCRIPTION--
php takes the non-encodings (8bit, binary) out of the candidate list first,
and a list left with ONE encoding is no contest: that encoding is the answer,
whatever the string reads as in it -- only strict detection still asks
whether the string is valid there (mb_check_encoding()'s rule). A list of
nothing but non-encodings is false. Here a lone UTF-16, UTF-32, UCS-2,
UCS-4, UTF-7 or UTF7-IMAP candidate was never chosen, so the answer was
false even when the string was valid in it.
--FILE--
<?php
$strs = ["hello", "h\xc3\xa9llo", "\xff\xfe\x41", "abc\x80", "\x00\x41", "+AKM-", "+AKM"];
foreach ($strs as $s) {
    foreach ([["UTF-16LE"], ["UCS-4"], ["UTF-7"], ["UTF7-IMAP"], ["8bit", "UTF-16"], ["UTF-32BE", "binary"], ["ASCII"], ["UTF-8"]] as $list) {
        echo bin2hex($s), " ", implode(",", $list), ": ",
            var_export(mb_detect_encoding($s, $list), true), " ",
            var_export(mb_detect_encoding($s, $list, true), true), "\n";
    }
}
var_dump(mb_detect_encoding("x", "8bit"), mb_detect_encoding("x", ["binary", "8bit"]));
--EXPECT--
68656c6c6f UTF-16LE: 'UTF-16LE' false
68656c6c6f UCS-4: 'UCS-4' false
68656c6c6f UTF-7: 'UTF-7' 'UTF-7'
68656c6c6f UTF7-IMAP: 'UTF7-IMAP' 'UTF7-IMAP'
68656c6c6f 8bit,UTF-16: 'UTF-16' false
68656c6c6f UTF-32BE,binary: 'UTF-32BE' false
68656c6c6f ASCII: 'ASCII' 'ASCII'
68656c6c6f UTF-8: 'UTF-8' 'UTF-8'
68c3a96c6c6f UTF-16LE: 'UTF-16LE' 'UTF-16LE'
68c3a96c6c6f UCS-4: 'UCS-4' false
68c3a96c6c6f UTF-7: 'UTF-7' false
68c3a96c6c6f UTF7-IMAP: 'UTF7-IMAP' false
68c3a96c6c6f 8bit,UTF-16: 'UTF-16' 'UTF-16'
68c3a96c6c6f UTF-32BE,binary: 'UTF-32BE' false
68c3a96c6c6f ASCII: 'ASCII' false
68c3a96c6c6f UTF-8: 'UTF-8' 'UTF-8'
fffe41 UTF-16LE: 'UTF-16LE' false
fffe41 UCS-4: 'UCS-4' false
fffe41 UTF-7: 'UTF-7' false
fffe41 UTF7-IMAP: 'UTF7-IMAP' false
fffe41 8bit,UTF-16: 'UTF-16' false
fffe41 UTF-32BE,binary: 'UTF-32BE' false
fffe41 ASCII: 'ASCII' false
fffe41 UTF-8: 'UTF-8' false
61626380 UTF-16LE: 'UTF-16LE' 'UTF-16LE'
61626380 UCS-4: 'UCS-4' 'UCS-4'
61626380 UTF-7: 'UTF-7' false
61626380 UTF7-IMAP: 'UTF7-IMAP' false
61626380 8bit,UTF-16: 'UTF-16' 'UTF-16'
61626380 UTF-32BE,binary: 'UTF-32BE' false
61626380 ASCII: 'ASCII' false
61626380 UTF-8: 'UTF-8' false
0041 UTF-16LE: 'UTF-16LE' 'UTF-16LE'
0041 UCS-4: 'UCS-4' false
0041 UTF-7: 'UTF-7' 'UTF-7'
0041 UTF7-IMAP: 'UTF7-IMAP' false
0041 8bit,UTF-16: 'UTF-16' 'UTF-16'
0041 UTF-32BE,binary: 'UTF-32BE' false
0041 ASCII: 'ASCII' 'ASCII'
0041 UTF-8: 'UTF-8' 'UTF-8'
2b414b4d2d UTF-16LE: 'UTF-16LE' false
2b414b4d2d UCS-4: 'UCS-4' false
2b414b4d2d UTF-7: 'UTF-7' 'UTF-7'
2b414b4d2d UTF7-IMAP: 'UTF7-IMAP' 'UTF7-IMAP'
2b414b4d2d 8bit,UTF-16: 'UTF-16' false
2b414b4d2d UTF-32BE,binary: 'UTF-32BE' false
2b414b4d2d ASCII: 'ASCII' 'ASCII'
2b414b4d2d UTF-8: 'UTF-8' 'UTF-8'
2b414b4d UTF-16LE: 'UTF-16LE' 'UTF-16LE'
2b414b4d UCS-4: 'UCS-4' 'UCS-4'
2b414b4d UTF-7: 'UTF-7' 'UTF-7'
2b414b4d UTF7-IMAP: 'UTF7-IMAP' 'UTF7-IMAP'
2b414b4d 8bit,UTF-16: 'UTF-16' 'UTF-16'
2b414b4d UTF-32BE,binary: 'UTF-32BE' false
2b414b4d ASCII: 'ASCII' 'ASCII'
2b414b4d UTF-8: 'UTF-8' 'UTF-8'
bool(false)
bool(false)
