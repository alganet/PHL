--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg reads escapes by Oniguruma's ruby syntax
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// a letter ruby syntax does not know is the letter; \h is a hex digit, \v the
// VT character; \p{...} takes the POSIX names (case, spaces and underscores
// ignored, ^ negates); \C-x and \M-x are characters; \uHHHH takes four digits;
// \k<n> is a numbered back-reference; \o{} is octal only with its digits
$cases = [['\N', 'N'], ['\O', 'O'], ['\i', 'i'], ['\T', 'T'], ['\Q.\E', 'Q.E'], ['\pL', 'pL'], ['\p', 'p'],
    ['\k', 'k'], ['\g', 'g'], ['\o', 'o'], ['\o{', 'o{'], ['\o{101}', 'A'],
    ['\h+', "\tFf9g"], ['\H+', "\tFf9g"], ['[\h]+', 'x0aF'], ['[\H]+', 'x0aF'], ['[^\h]', 'f-'], ['\v', "\x0c\x0b"], ['[\v]', "\x0b"],
    ['\p{Alnum}+', '-ab1-'], ['\p{ al_num }', 'a'], ['\p{^Word}', 'a-'], ['\P{^Word}', '-a'], ['[\P{Alnum}]', 'a-'],
    ['\p{Alpha}', "\u{2160}"], ['\p{Punct}', '$!'], ['\p{XDigit}', "\u{ff21}F"], ['\p{Word}', "\u{301}"], ['\p{Assigned}', "\u{378}x"],
    ['\p{Space}', "\u{a0}"], ['\p{Foo}', 'x'], ['\p{^Foo Bar}', 'x'],
    ['\C-a', "\x01"], ['\C-?', "\x7f"], ['\M-a', "\u{e1}"], ['\M-\C-a', "\u{81}"], ['[\C-a]', "\x01"], ['\C', 'x'], ['\C-', 'x'], ['\M-', 'x'],
    ['é', "\u{e9}"], ['\u12', 'x'], ['\uZ', 'x'], ['\u', 'u'], ['\x{110000}', 'x'], ['[\x{110000}a]', 'a'], ['\x{140000}', 'x'],
    ['(a)\k<1>', 'aa'], ['(a)(b)\k<-1>', 'abb'], ['\8', '8'], ['(a)\2', 'a2']];
foreach ($cases as [$p, $s]) {
    $m = [];
    $r = mb_ereg($p, $s, $m);
    echo "$p ", json_encode($r), ' ', bin2hex($m[0] ?? ''), "\n";
}
// the rows without Unicode classes: POSIX meanings, a CJK character a word one
foreach (['EUC-JP', 'ISO-8859-1', 'ASCII'] as $e) {
    mb_regex_encoding($e);
    foreach ([['\h+', 'a1 '], ['\p{Alpha}+', 'ab1'], ['\p{Graph}+', "ab\xa4\xa2 "], ['\M-a', "\xe1"], ['\C-a', "\x01"]] as [$p, $s]) {
        $m = [];
        $r = mb_ereg($p, $s, $m);
        echo "$e $p ", json_encode($r), ' ', bin2hex($m[0] ?? ''), "\n";
    }
}
mb_regex_encoding('UTF-8');
?>
--EXPECTF--
\N true 4e
\O true 4f
\i true 69
\T true 54
\Q.\E true 512e45
\pL true 704c
\p true 70
\k true 6b
\g true 67
\o true 6f
\o{ true 6f7b
\o{101} true 41
\h+ true 466639
\H+ true 09
[\h]+ true 306146
[\H]+ true 78
[^\h] true 2d
\v true 0b
[\v] true 0b
\p{Alnum}+ true 616231
\p{ al_num } true 61
\p{^Word} true 2d
\P{^Word} true 61
[\P{Alnum}] true 2d
\p{Alpha} true e285a0
\p{Punct} true 21
\p{XDigit} true 46
\p{Word} true cc81
\p{Assigned} true 78
\p{Space} true c2a0

Warning: mb_ereg(): mbregex compile err: invalid character property name {Foo} in %s on line 17
\p{Foo} false 

Warning: mb_ereg(): mbregex compile err: invalid character property name {Foo Bar} in %s on line 17
\p{^Foo Bar} false 
\C-a true 01
\C-? true 7f
\M-a true c3a1
\M-\C-a true c281
[\C-a] true 01

Warning: mb_ereg(): mbregex compile err: end pattern at control in %s on line 17
\C false 

Warning: mb_ereg(): mbregex compile err: end pattern at control in %s on line 17
\C- false 

Warning: mb_ereg(): mbregex compile err: end pattern at meta in %s on line 17
\M- false 
é true c3a9

Warning: mb_ereg(): mbregex compile err: invalid code point value in %s on line 17
\u12 false 

Warning: mb_ereg(): mbregex compile err: invalid code point value in %s on line 17
\uZ false 
\u true 75
\x{110000} false 
[\x{110000}a] true 61

Warning: mb_ereg(): mbregex compile err: invalid code point value in %s on line 17
\x{140000} false 
(a)\k<1> true 6161
(a)(b)\k<-1> true 616262

Warning: mb_ereg(): mbregex compile err: invalid backref number/name in %s on line 17
\8 false 

Warning: mb_ereg(): mbregex compile err: invalid backref number/name in %s on line 17
(a)\2 false 
EUC-JP \h+ true 6131
EUC-JP \p{Alpha}+ true 6162
EUC-JP \p{Graph}+ true 6162a4a2
EUC-JP \M-a false 
EUC-JP \C-a true 01
ISO-8859-1 \h+ true 6131
ISO-8859-1 \p{Alpha}+ true 6162
ISO-8859-1 \p{Graph}+ true 6162a4a2
ISO-8859-1 \M-a true e1
ISO-8859-1 \C-a true 01
ASCII \h+ true 6131
ASCII \p{Alpha}+ true 6162
ASCII \p{Graph}+ false 
ASCII \M-a false 
ASCII \C-a true 01
