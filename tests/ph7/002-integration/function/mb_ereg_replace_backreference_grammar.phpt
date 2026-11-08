--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg_replace() reads \k<name>, \k'name' and \k<n> in its replacement, stepping it by the regex encoding's characters
--FILE--
<?php
mb_regex_set_options('');
echo mb_ereg_replace('(?<a>\s*)(?<b>\w+)(?<c>\s*)', '\k<a>_\k<b>_\k<c>', 'a b c d e' ), "\n";
echo mb_ereg_replace('(?<word>[a-z]+)', "<\k'word'>", 'abc def ghi'), "\n";
echo mb_ereg_replace('(1)(2)(3)(4)(5)(6)(7)(8)(9)(a)(\10)', '\k<0>-\k<10>-', '123456789aa'), "\n";
echo mb_ereg_replace('(1)(2)(3)(4)(5)(6)(7)(8)(9)(a)(\10)', "\k'0'-\k'10'-", '123456789aa'), "\n";
echo mb_ereg_replace('a', "\k'0'_\k<01>", 'a'), "\n";
echo mb_ereg_replace('(?<a>A)\k<a>', '-\1-', 'AA'), "\n";
echo mb_ereg_replace('(\w)\1', '-\k<>-', 'AA'), "\n";
echo mb_ereg_replace('(?<a>\w+)', '-\k<a', 'AA'), "\n";
echo mb_ereg_replace('(?<a>\w+)', '-\k<a>\k<b>\k<0>\k<9>-', 'AA'), "\n";
echo mb_ereg_replace('(\w)(\w)', '[\2\1\0\3\\\\1\x\\]', 'AB'), "\n";
echo mb_ereg_replace('(\w)', '[\k<1>\k\'1\'\k<99999999999999999999>\k<4294967297>\k\k<\k<a\'\ké]', 'A'), "\n";
echo mb_ereg_replace('(?<n>a)|(?<n>b)', '[\k<n>]', 'ab'), "\n";
echo mb_ereg_replace('(x)?a', '[\1]', 'a'), "\n";
echo mb_ereg_replace('a', "\\", 'a'), "|\n";
echo mb_ereg_replace('a', "é\\é\\", 'a'), "|\n";
echo mb_ereg_replace('(?<é>a)', "\\k<é>!", 'a'), "|\n";
mb_regex_encoding('SJIS');
echo bin2hex(mb_ereg_replace('(a)', "\x83\\1\\1", 'a')), "\n";
mb_regex_encoding('EUC-JP');
echo bin2hex(mb_ereg_replace('(a)', "\x8f\\1\\1\\1", 'a')), "\n";
--EXPECT--
_a_ _b_ _c_ _d_ _e_
<abc> <def> <ghi>
123456789aa-a-
123456789aa-a-
a_\k<01>
-\1-
-\k<>-
-\k<a
-AA\k<b>\k<0>\k<9>-
[BAAB\3\A\x\]
[AA\k<99999999999999999999>A\k\k<\k<a'\ké]
[a][b]
[]
\|
é\é\|
a!|
835c3161
8f5c316161
