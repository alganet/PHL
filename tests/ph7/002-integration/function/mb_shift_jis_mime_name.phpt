--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring finds SJIS by its MIME name Shift_JIS
--FILE--
<?php
// php looks an encoding up by its MIME charset name as well: SJIS answers to
// "Shift_JIS" (any case) though the name is not one of its aliases.
$sjis = "\x93\xfa\x96\x7b";   // two kanji in Shift_JIS
foreach (['Shift_JIS', 'shift_jis', 'SJIS', 'x-sjis'] as $name) {
    echo $name, ": ", bin2hex(mb_convert_encoding($sjis, 'UTF-8', $name)), " ",
        mb_strlen($sjis, $name), " ", var_export(mb_check_encoding($sjis, $name), true), "\n";
}
var_dump(mb_encoding_aliases('Shift_JIS'));
var_dump(mb_preferred_mime_name('shift_jis'));
var_dump(mb_internal_encoding('Shift_JIS'), mb_internal_encoding());
--EXPECT--
Shift_JIS: e697a5e69cac 2 true
shift_jis: e697a5e69cac 2 true
SJIS: e697a5e69cac 2 true
x-sjis: e697a5e69cac 2 true
array(2) {
  [0]=>
  string(6) "x-sjis"
  [1]=>
  string(9) "SHIFT-JIS"
}
string(9) "Shift_JIS"
bool(true)
string(4) "SJIS"
