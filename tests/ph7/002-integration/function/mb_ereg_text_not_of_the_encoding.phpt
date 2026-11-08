--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The mbregex family refuses a pattern or subject that is not text of the regex encoding, each in php's way
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function t($f) { try { var_dump($f()); } catch (\Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
echo "-- subjects\n";
t(fn() => mb_ereg('a', "a\xff", $m)); var_dump($m);
t(fn() => mb_eregi('a', "a\xff"));
t(fn() => mb_ereg_replace('a', 'b', "a\xff"));
t(fn() => mb_eregi_replace('a', 'b', "a\xff"));
t(fn() => mb_ereg_replace_callback('a', fn($m) => 'b', "a\xff"));
t(fn() => mb_ereg_replace('(', 'b', "a\xff"));
t(fn() => mb_split('a', "a\xff"));
t(fn() => mb_split('(', "a\xff"));
t(fn() => mb_ereg_match('a', "a\xff"));
t(fn() => mb_ereg_search_init("a\xffa", 'a'));
t(fn() => mb_ereg_search_getpos());
t(fn() => mb_ereg_search());
echo "-- patterns\n";
t(fn() => mb_ereg("a\xff", "a"));
t(fn() => mb_eregi("a\xff", "a"));
t(fn() => mb_ereg_replace("a\xff", 'b', "a"));
t(fn() => mb_split("a\xff", "a"));
t(fn() => mb_ereg_match("a\xff", "a"));
t(fn() => mb_ereg_search_init("abc", "a\xff"));
t(fn() => mb_ereg_search("a\xff"));
mb_regex_encoding('EUC-JP');
t(fn() => mb_ereg("a\xff", "a"));
t(fn() => mb_ereg("a\x8e", "a"));
mb_regex_encoding('ISO-8859-1');
t(fn() => mb_ereg("a\xff", "a\xff"));
mb_regex_encoding('SJIS');
t(fn() => mb_ereg("a\x81", "a"));
t(fn() => mb_ereg("a", "a\x81"));
--EXPECTF--
-- subjects
bool(false)

Warning: Undefined variable $m in %s on line 4
NULL
bool(false)
NULL
NULL
NULL
NULL
bool(false)
bool(false)
bool(false)
bool(false)
int(3)
bool(false)
-- patterns

Warning: mb_ereg(): Pattern is not valid under UTF-8 encoding in %s on line 17
bool(false)

Warning: mb_eregi(): Pattern is not valid under UTF-8 encoding in %s on line 18
bool(false)

Warning: mb_ereg_replace(): Pattern is not valid under UTF-8 encoding in %s on line 19
bool(false)

Warning: mb_split(): Pattern is not valid under UTF-8 encoding in %s on line 20
bool(false)

Warning: mb_ereg_match(): Pattern is not valid under UTF-8 encoding in %s on line 21
bool(false)

Warning: mb_ereg_search_init(): Pattern is not valid under UTF-8 encoding in %s on line 22
bool(false)

Warning: mb_ereg_search(): Pattern is not valid under UTF-8 encoding in %s on line 23
bool(false)

Warning: mb_ereg(): Pattern is not valid under EUC-JP encoding in %s on line 25
bool(false)

Warning: mb_ereg(): Pattern is not valid under EUC-JP encoding in %s on line 26
bool(false)
bool(true)

Warning: mb_ereg(): Pattern is not valid under SJIS encoding in %s on line 30
bool(false)
bool(false)
