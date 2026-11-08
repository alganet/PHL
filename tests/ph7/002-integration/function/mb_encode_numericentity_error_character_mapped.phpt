--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_encode_numericentity() runs an invalid byte through the map as 0xFFFFFFFF and substitutes it only when no range takes it
--FILE--
<?php
$convmap = [0xffffffff, 0xffffffff, 0x540a0af7, 0x5a485054];
echo mb_encode_numericentity("\xFF", $convmap, "ASCII", true), "\n";
echo mb_encode_numericentity("a\xFFb", $convmap, "ASCII"), "\n";
echo mb_encode_numericentity("a\xFFb", [0x80, 0xffffffff, 0, 0xffffffff], "UTF-8"), "\n";
echo mb_encode_numericentity("a\xFFb\xC3\xA9", [0x80, 0x10ffff, 0, 0xffffff], "UTF-8"), "\n";
echo mb_encode_numericentity("a\xFFb", [0xfffffff0, 0xffffffff, 1, 0xffffffff], "UTF-8"), "\n";
echo mb_encode_numericentity("a\xFFb", [0, 0xffffffff, 0, 0], "UTF-8"), "\n";
--EXPECT--
&#x50080054;
a&#1342701652;b
a&#4294967295;b
a?b&#233;
a&#0;b
&#0;&#0;&#0;
