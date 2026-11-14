--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg reads bracket classes by Oniguruma's ruby syntax
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// a class may nest classes (a union) and be cut by && into sets that
// intersect, an empty side being the empty set; ^ negates the whole; a hyphen
// after a range, a nested class or before && is a hyphen, a class item cannot
// open a range, and a backwards range is refused where it is read
$pats = ['[a&&b]', '[a-z&&[^aeiou]]+', '[\w&&\D]+', '[^a-z&&b-y]+', '[a-c[x-z]]+', '[[a-c][x-z]]+', '[^[a-c]]+',
    '[a[^b]]+', '[&&a]', '[a&&]', '[&&]', '[a&&&&b]', '[a-z&&b-d&&c]', '[a-z&&[b-d]&&[^c]]+', '[[:alpha:]&&[^a-c]]+',
    '[\p{L}&&\p{Lu}]+', '[a-&&z]', '[&]', '[a&b]+', '[a-z&&]+', '[[&&]]', '[[]', '[[a]', '[a[]]', '[[]]',
    '[a-z&&[^[b]]]+', '[^[^a]]+', '[[^a]&&[^b]]+', '[\w-a]', '[a-\d]', '[0-9-\p{Alpha}]+', '[\d-\w]', '[[x-z]-a-f]+',
    '[\w-&&]', '[[]-&]', '[z-a]', '[..]+', '[=]+', '[:x]+', '[[:digit:][x]]+', '[\x41-\x43&&B]'];
$s = "abcdexyzBCD 123 &]-[!^.=:";
foreach ($pats as $p) {
    $m = [];
    $r = mb_ereg($p, $s, $m);
    echo "$p ", json_encode($r), ' ', json_encode($m[0] ?? null), "\n";
}
// under a CJK encoding: a multibyte character is a word one, and a negated
// POSIX item takes the characters above ASCII
mb_regex_encoding('EUC-JP');
foreach (['[[:^space:][:digit:]]+', '[^[:alpha:]\s]+', '[\W&&[^ ]]+', '[\w&&[^a-z]]+', '[^\W]+'] as $p) {
    $m = [];
    var_dump(mb_ereg($p, "ab \xa4\xa2\xc6\xfc 12-", $m), bin2hex($m[0] ?? ''));
}
mb_regex_encoding('UTF-8');
?>
--EXPECTF--
[a&&b] false null
[a-z&&[^aeiou]]+ true "bcd"
[\w&&\D]+ true "abcdexyzBCD"
[^a-z&&b-y]+ true "a"
[a-c[x-z]]+ true "abc"
[[a-c][x-z]]+ true "abc"
[^[a-c]]+ true "dexyzBCD 123 &]-[!^.=:"
[a[^b]]+ true "a"
[&&a] false null
[a&&] false null
[&&] false null
[a&&&&b] false null
[a-z&&b-d&&c] true "c"
[a-z&&[b-d]&&[^c]]+ true "b"
[[:alpha:]&&[^a-c]]+ true "dexyzBCD"
[\p{L}&&\p{Lu}]+ true "BCD"
[a-&&z] false null
[&] true "&"
[a&b]+ true "ab"
[a-z&&]+ false null
[[&&]] false null

Warning: mb_ereg(): mbregex compile err: empty char-class in %s on line 14
[[] false null

Warning: mb_ereg(): mbregex compile err: premature end of char-class in %s on line 14
[[a] false null

Warning: mb_ereg(): mbregex compile err: premature end of char-class in %s on line 14
[a[]] false null

Warning: mb_ereg(): mbregex compile err: premature end of char-class in %s on line 14
[[]] false null
[a-z&&[^[b]]]+ true "a"
[^[^a]]+ true "a"
[[^a]&&[^b]]+ true "cdexyzBCD 123 &]-[!^.=:"

Warning: mb_ereg(): mbregex compile err: unmatched range specifier in char-class in %s on line 14
[\w-a] false null

Warning: mb_ereg(): mbregex compile err: char-class value at end of range in %s on line 14
[a-\d] false null
[0-9-\p{Alpha}]+ true "abcdexyzBCD"

Warning: mb_ereg(): mbregex compile err: unmatched range specifier in char-class in %s on line 14
[\d-\w] false null
[[x-z]-a-f]+ true "abcdexyz"
[\w-&&] false null

Warning: mb_ereg(): mbregex compile err: empty range in char class in %s on line 14
[[]-&] false null

Warning: mb_ereg(): mbregex compile err: empty range in char class in %s on line 14
[z-a] false null
[..]+ true "."
[=]+ true "="
[:x]+ true "x"
[[:digit:][x]]+ true "x"
[\x41-\x43&&B] true "B"
bool(true)
string(4) "6162"
bool(true)
string(8) "a4a2c6fc"
bool(true)
string(2) "2d"
bool(true)
string(8) "a4a2c6fc"
bool(true)
string(4) "6162"
