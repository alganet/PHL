--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_decode names a raw control byte between tokens a control character error
--FILE--
<?php
// A raw control byte between JSON tokens -- a NUL, \x01 ... \x1f -- is
// JSON_ERROR_CTRL_CHAR wherever it sits, as it is inside a string; tab, line
// feed, carriage return and space are whitespace, and DEL is a syntax error.
foreach (["\x00", "\x01", "\x1f", "[1,\x00]", "\x00[1]", "[1]\x00", " \x00 ", "\"a\x01\"",
          "\t[1]\r\n", "\x7f", "[1]\x7f"] as $s) {
    $r = json_decode($s);
    echo bin2hex($s), ' ', json_last_error(), ' ', json_last_error_msg(), ' ',
        json_validate($s) ? 'valid' : 'invalid', "\n";
}
--EXPECT--
00 3 Control character error, possibly incorrectly encoded invalid
01 3 Control character error, possibly incorrectly encoded invalid
1f 3 Control character error, possibly incorrectly encoded invalid
5b312c005d 3 Control character error, possibly incorrectly encoded invalid
005b315d 3 Control character error, possibly incorrectly encoded invalid
5b315d00 3 Control character error, possibly incorrectly encoded invalid
200020 3 Control character error, possibly incorrectly encoded invalid
22610122 3 Control character error, possibly incorrectly encoded invalid
095b315d0d0a 0 No error valid
7f 4 Syntax error invalid
5b315d7f 4 Syntax error invalid
