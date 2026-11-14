--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring.language sets the detect order a run starts with, as php's does
--INI--
mbstring.language=Japanese
--FILE--
<?php
/* php reads mbstring.language at startup and takes its language's detect
 * order -- Japanese's is ASCII, JIS, UTF-8, EUC-JP, SJIS -- unless
 * mbstring.detect_order names one; mb_language() later moves nothing, and
 * mb_detect_order() still replaces it. */
echo json_encode(mb_detect_order()), " ", mb_language(), "\n";
foreach (["abc", "\xc6\xfc\xcb\xdc", "\x93\xfa\x96\x7b", "\x1b\$B\x46\x7c\x1b(B", "\xe6\x97\xa5"] as $s) echo bin2hex($s), ": ", var_export(mb_detect_encoding($s), true), " ", var_export(mb_detect_encoding($s, null, true), true), "\n";
mb_language('English');
echo json_encode(mb_detect_order()), " ", mb_language(), "\n";
mb_detect_order('UTF-8,SJIS');
echo json_encode(mb_detect_order()), "\n";
--EXPECT--
["ASCII","JIS","UTF-8","EUC-JP","SJIS"] Japanese
616263: 'ASCII' 'ASCII'
c6fccbdc: 'EUC-JP' 'EUC-JP'
93fa967b: 'SJIS' 'SJIS'
1b2442467c1b2842: 'JIS' 'JIS'
e697a5: 'UTF-8' 'UTF-8'
["ASCII","JIS","UTF-8","EUC-JP","SJIS"] English
["UTF-8","SJIS"]
