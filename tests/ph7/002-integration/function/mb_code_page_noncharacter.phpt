--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_convert_encoding() writes U+FFFF into a single-byte code page as the substitute character, not as one of the page's undefined bytes
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
/* U+FFFF is a noncharacter no code page holds. The pages with undefined bytes
 * are the ones it used to land in: ISO-8859-3 wrote it as 0xF0, ISO-8859-6 and
 * ArmSCII-8 as 0xFF, Windows-1254 as 0x9E, Windows-1251 as 0x98. A page with no
 * gap (ISO-8859-2) is the control. */
foreach (['ISO-8859-3', 'ISO-8859-6', 'ISO-8859-7', 'ISO-8859-8', 'Windows-1251',
          'Windows-1254', 'ArmSCII-8', 'ISO-8859-2'] as $p) {
    echo str_pad($p, 13), bin2hex(mb_convert_encoding("a\u{FFFF}b", $p, 'UTF-8')), ' ',
         var_export(mb_check_encoding(mb_convert_encoding("\u{FFFF}", $p, 'UTF-8'), $p), true), "\n";
}
mb_substitute_character('none');
echo bin2hex(mb_convert_encoding("a\u{FFFF}b", 'ISO-8859-3', 'UTF-8')), "\n";
mb_substitute_character('long');
echo mb_convert_encoding("a\u{FFFF}b", 'ISO-8859-6', 'UTF-8'), "\n";
?>
--EXPECT--
ISO-8859-3   613f62 true
ISO-8859-6   613f62 true
ISO-8859-7   613f62 true
ISO-8859-8   613f62 true
Windows-1251 613f62 true
Windows-1254 613f62 true
ArmSCII-8    613f62 true
ISO-8859-2   613f62 true
6162
aU+FFFFb
