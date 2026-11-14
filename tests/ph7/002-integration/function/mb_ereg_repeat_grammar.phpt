--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg reads repeats by Oniguruma's ruby syntax
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// a repeat of a repeat repeats the whole; a fixed {n} takes no lazy or
// possessive mark, an interval no possessive one; {,m} is {0,m}; {n,m} with
// n > m is the possessive {m,n}; counts run to 100000; an anchor, a
// look-around or \K is no repeat target
$pats = ['a**', 'a+*', 'a?*', '.*??', 'a+?+', 'a+??', 'a???', 'a**?', 'a*{2}', 'a+{2}', 'a{2}*', 'a{2}{3}',
    'a{2}?', 'a{2}??', 'a{2}+', 'a{2,}+', 'a{2,3}+', 'a{2,3}?', 'a{,2}', 'a{,2}?', 'a{,2}+', 'a{,0}', 'a{2,1}',
    'a{3,1}?', 'a{2}?{3}', 'x*{,2}', '(?:ab){2}?', '\d{2}?', 'a*+', 'a?+', '(ab)*+', 'a{,}', 'a{ 1}',
    '(?=a){2}', '(?<!a)?', '\b?', '\B*', '^*', '$+', '\A?', '\z*', '\G?', '\K+', '(?=a)*+', 'a{100001}',
    '\Qa+\E*', '(?x) a {2} ? # c', '(?#c)a{2}'];
foreach (['aaaaab', 'b', 'abab'] as $s) {
    foreach ($pats as $p) {
        $m = [];
        $r = mb_ereg($p, $s, $m);
        echo "$s $p ", json_encode($r), ' ', json_encode($m[0] ?? null), "\n";
    }
}
var_dump(mb_ereg('a{70000}', str_repeat('a', 70000), $m), strlen($m[0]));
var_dump(mb_ereg('a{65536,70000}', str_repeat('a', 80000), $m), strlen($m[0]));
var_dump(mb_ereg_replace('a{2}?', '-', 'aaab'), mb_split('a+{2}', 'xaaybz'));
?>
--EXPECTF--
aaaaab a** true "aaaaa"
aaaaab a+* true "aaaaa"
aaaaab a?* true "aaaaa"
aaaaab .*?? true false
aaaaab a+?+ true "aaaaa"
aaaaab a+?? true "a"
aaaaab a??? true false
aaaaab a**? true false
aaaaab a*{2} true "aaaaa"
aaaaab a+{2} true "aaaaa"
aaaaab a{2}* true "aaaa"
aaaaab a{2}{3} false null
aaaaab a{2}? true "aa"
aaaaab a{2}?? true false
aaaaab a{2}+ true "aaaa"
aaaaab a{2,}+ true "aaaaa"
aaaaab a{2,3}+ true "aaaaa"
aaaaab a{2,3}? true "aa"
aaaaab a{,2} true "aa"
aaaaab a{,2}? true false
aaaaab a{,2}+ true "aaaaa"
aaaaab a{,0} true false
aaaaab a{2,1} true "aa"
aaaaab a{3,1}? true "aaa"
aaaaab a{2}?{3} true "aaaa"
aaaaab x*{,2} true false
aaaaab (?:ab){2}? true false
aaaaab \d{2}? true false
aaaaab a*+ true "aaaaa"
aaaaab a?+ true "a"
aaaaab (ab)*+ true false
aaaaab a{,} false null
aaaaab a{ 1} false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab (?=a){2} false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab (?<!a)? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab \b? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab \B* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab ^* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab $+ false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab \A? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab \z* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab \G? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab \K+ false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
aaaaab (?=a)*+ false null

Warning: mb_ereg(): mbregex compile err: too big number for repeat range in %s on line 14
aaaaab a{100001} false null
aaaaab \Qa+\E* false null
aaaaab (?x) a {2} ? # c true "aa"
aaaaab (?#c)a{2} true "aa"
b a** true false
b a+* true false
b a?* true false
b .*?? true false
b a+?+ false null
b a+?? true false
b a??? true false
b a**? true false
b a*{2} true false
b a+{2} false null
b a{2}* true false
b a{2}{3} false null
b a{2}? true false
b a{2}?? true false
b a{2}+ false null
b a{2,}+ false null
b a{2,3}+ false null
b a{2,3}? false null
b a{,2} true false
b a{,2}? true false
b a{,2}+ true false
b a{,0} true false
b a{2,1} false null
b a{3,1}? true false
b a{2}?{3} true false
b x*{,2} true false
b (?:ab){2}? true false
b \d{2}? true false
b a*+ true false
b a?+ true false
b (ab)*+ true false
b a{,} false null
b a{ 1} false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b (?=a){2} false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b (?<!a)? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b \b? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b \B* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b ^* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b $+ false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b \A? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b \z* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b \G? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b \K+ false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
b (?=a)*+ false null

Warning: mb_ereg(): mbregex compile err: too big number for repeat range in %s on line 14
b a{100001} false null
b \Qa+\E* false null
b (?x) a {2} ? # c true false
b (?#c)a{2} false null
abab a** true "a"
abab a+* true "a"
abab a?* true "a"
abab .*?? true false
abab a+?+ true "a"
abab a+?? true "a"
abab a??? true false
abab a**? true false
abab a*{2} true "a"
abab a+{2} false null
abab a{2}* true false
abab a{2}{3} false null
abab a{2}? true false
abab a{2}?? true false
abab a{2}+ false null
abab a{2,}+ false null
abab a{2,3}+ false null
abab a{2,3}? false null
abab a{,2} true "a"
abab a{,2}? true false
abab a{,2}+ true "a"
abab a{,0} true false
abab a{2,1} true "a"
abab a{3,1}? true "a"
abab a{2}?{3} true false
abab x*{,2} true false
abab (?:ab){2}? true "abab"
abab \d{2}? true false
abab a*+ true "a"
abab a?+ true "a"
abab (ab)*+ true "abab"
abab a{,} false null
abab a{ 1} false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab (?=a){2} false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab (?<!a)? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab \b? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab \B* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab ^* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab $+ false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab \A? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab \z* false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab \G? false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab \K+ false null

Warning: mb_ereg(): mbregex compile err: target of repeat operator is invalid in %s on line 14
abab (?=a)*+ false null

Warning: mb_ereg(): mbregex compile err: too big number for repeat range in %s on line 14
abab a{100001} false null
abab \Qa+\E* false null
abab (?x) a {2} ? # c true false
abab (?#c)a{2} false null
bool(true)
int(70000)
bool(true)
int(70000)
string(6) "--a-b-"
array(2) {
  [0]=>
  string(1) "x"
  [1]=>
  string(3) "ybz"
}
