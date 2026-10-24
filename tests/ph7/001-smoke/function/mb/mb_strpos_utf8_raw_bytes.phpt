--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_strpos() and mb_strrpos() under UTF-8 search raw bytes and count positions by non-continuation bytes, as php does on invalid input too
--FILE--
<?php
/* Under UTF-8 php searches the raw bytes: a match may start inside a
 * character, a non-negative $offset walks the lead-byte table, a negative one
 * counts back the bytes that are not continuation bytes (0x80..0xBF), and the
 * position is how many such bytes precede the match -- the character index on
 * valid input, while a stray continuation byte counts for nothing. mb_strstr()
 * and mb_strrchr() cut the decoded string at that number. */
foreach ([["\xC3\xA4", "\xA4"], ["a\xC3\xA4b", "\xA4b"], ["\xA4\xA4x\xA4x", "x"], ["\xA4\xA4x\xA4x", "x", 2], ["\xA4\xA4x\xA4x", "x", -1],
          ["\xA4\xA4x\xA4x", "x", -2], ["\xA4\xA4x\xA4x", "x", 3], ["\xA4\xA4x\xA4x", "x", -4], ["\xA4ab", "", 1],
          ["\xA4\xA4ab", "b", -1], ["h\xC3\xA9llo", "l", -2]] as $mbpRow) {
    [$mbpH, $mbpN] = $mbpRow;
    $mbpOff = $mbpRow[2] ?? 0;
    echo bin2hex($mbpH), '/', bin2hex($mbpN), '@', $mbpOff, ' ';
    foreach (['mb_strpos', 'mb_strrpos', 'mb_stripos'] as $mbpFn) {
        try { echo var_export($mbpFn($mbpH, $mbpN, $mbpOff, 'UTF-8'), true), ' '; } catch (ValueError $mbpE) { echo 'ValueError '; }
    }
    echo bin2hex((string)mb_strstr($mbpH, $mbpN, false, 'UTF-8')), ' ', bin2hex((string)mb_strrchr($mbpH, $mbpN, true, 'UTF-8')), "\n";
}
?>
--EXPECT--
c3a4/a4@0 1 1 false  c3a4
61c3a462/a462@0 2 2 false 62 61c3a4
a4a478a478/78@0 0 1 2 3f3f783f78 3f
a4a478a478/78@2 0 1 2 3f3f783f78 3f
a4a478a478/78@-1 1 1 4 3f3f783f78 3f
a4a478a478/78@-2 0 0 4 3f3f783f78 3f
a4a478a478/78@3 1 1 4 3f3f783f78 3f
a4a478a478/78@-4 ValueError ValueError 2 3f3f783f78 3f
a46162/@1 0 2 1 3f6162 3f61
a4a46162/62@-1 1 1 3 3f6162 3f
68c3a96c6c6f/6c@-2 3 3 3 6c6c6f 68c3a96c
