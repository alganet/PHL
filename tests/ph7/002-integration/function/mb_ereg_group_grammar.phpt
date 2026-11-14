--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg reads group syntax by Oniguruma's ruby syntax
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// i, m and x are the only option letters; PCRE2's other (? forms and the
// (*VERB)s are refused in Oniguruma's words; the absent group (?~x) takes
// characters until an x would start
$cases = [['(?)', 'a'], ['(?^)', 'a'], ['(?^i)a', 'a'], ['(?s)a', 'a'], ['(?n)a', 'a'], ['(?U)a', 'a'], ['(?J)a', 'a'],
    ['(?P<n>a)', 'a'], ['(?P=n)', 'a'], ['(?|a|b)', 'a'], ['(?C)', 'a'], ['(?R)', 'a'], ['(?1)(a)', 'aa'], ['(?&n)', 'a'],
    ['(*FAIL)', 'a'], ['(*SKIP)', 'a'], ['(*UCP)a', 'a'], ['(?(?=a)a|b)', 'a'], ['(?', 'a'], ['(?i', 'a'], ['(?#c', 'a'],
    ['(?<', 'a'], ['(?~', 'a'], ['(?~|', 'a'], ['(?-)', 'a'], ['(?--i)A', 'a'], ['(?im-:A)', 'a'], ['(?x:a b)', 'ab'],
    ['(?i)A', 'a'], ['(a)(?(1)a|b)', 'aa'], ['(?(1)a|b)', 'a'],
    ['/\*(?~\*/)\*/', 'a /* x */ b /* y */'], ['(?~ab)', 'xxabyyab'], ['(?~ab)c', 'xacxabc'], ['(?~a|b)', 'xyzbq'],
    ['a(?~)', 'ab'], ['(?~a)+', 'bbab'], ['(?~(a))', 'bab'], ['(?~\n)', "ab\ncd"], ['(?~|ab)x', 'abx'], ['(?~|)x', 'x']];
foreach ($cases as [$p, $s]) {
    $m = [];
    $r = mb_ereg($p, $s, $m);
    echo "$p ", json_encode($r), ' ', json_encode($m), ' ', json_encode(mb_ereg_replace($p, '<\0>', $s)), "\n";
}
?>
--EXPECTF--

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?^) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?^i)a false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?s)a false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?n)a false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?U)a false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?J)a false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?P<n>a) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?P=n) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?|a|b) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?C) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?R) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?1)(a) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: undefined group option in %s on line 14
(?&n) false [] 
Warning: mb_ereg_replace(): mbregex compile err: undefined group option in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 14
(*FAIL) false [] 
Warning: mb_ereg_replace(): mbregex compile err: target of repeat operator is not specified in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 14
(*SKIP) false [] 
Warning: mb_ereg_replace(): mbregex compile err: target of repeat operator is not specified in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 14
(*UCP)a false [] 
Warning: mb_ereg_replace(): mbregex compile err: target of repeat operator is not specified in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: target of repeat operator is not specified in %s on line 14
(?(?=a)a|b) false [] 
Warning: mb_ereg_replace(): mbregex compile err: target of repeat operator is not specified in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: end pattern in group in %s on line 14
(? false [] 
Warning: mb_ereg_replace(): mbregex compile err: end pattern in group in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: end pattern in group in %s on line 14
(?i false [] 
Warning: mb_ereg_replace(): mbregex compile err: end pattern in group in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: end pattern in group in %s on line 14
(?#c false [] 
Warning: mb_ereg_replace(): mbregex compile err: end pattern in group in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: end pattern with unmatched parenthesis in %s on line 14
(?< false [] 
Warning: mb_ereg_replace(): mbregex compile err: end pattern with unmatched parenthesis in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: end pattern in group in %s on line 14
(?~ false [] 
Warning: mb_ereg_replace(): mbregex compile err: end pattern in group in %s on line 15
false

Warning: mb_ereg(): mbregex compile err: end pattern in group in %s on line 14
(?~| false [] 
Warning: mb_ereg_replace(): mbregex compile err: end pattern in group in %s on line 15
false
(?-) true [false] "<>a<>"
(?--i)A false [] "a"
(?im-:A) true ["a"] "<a>"
(?x:a b) true ["ab"] "<ab>"
(?i)A true ["a"] "<a>"
(a)(?(1)a|b) true ["aa","a"] "<aa>"

Warning: mb_ereg(): mbregex compile err: invalid backref number/name in %s on line 14
(?(1)a|b) false [] 
Warning: mb_ereg_replace(): mbregex compile err: invalid backref number/name in %s on line 15
false
/\*(?~\*/)\*/ true ["\/* x *\/"] "a <\/* x *\/> b <\/* y *\/>"
(?~ab) true ["xx"] "<xx><>a<byy><>a<b><>"
(?~ab)c true ["xac"] "<xac>xa<bc>"
(?~a|b) true ["xyz"] "<xyz><>b<q><>"
a(?~) true ["a"] "<a>b"
(?~a)+ true ["bb"] "<bb><>a<b><>"
(?~(a)) true ["b",false] "<b><>a<b><>"
(?~\n) true ["ab"] "<ab><>\n<cd><>"
(?~|ab)x true ["x"] "ab<x>"
(?~|)x true ["x"] "<x>"
