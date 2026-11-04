--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty regex match is retried at the same offset before stepping on
--FILE--
<?php
// After an EMPTY match the regex functions do what Perl's /g does: try again
// at the same offset, anchored, refusing an empty match there -- so a lazy
// quantifier then takes its non-empty match, and a \K that reports past the
// offset is taken -- and only if that fails step one character on. Every
// function that walks a subject shares the rule.
foreach (['/a*?/', '~.{3}\K~', '/(?=b)|b/', '/x*/'] as $p) {
    $s = 'aabbaab';
    echo $p, "\n";
    preg_match_all($p, $s, $m, PREG_OFFSET_CAPTURE);
    echo '  match_all ', json_encode($m[0]), "\n";
    preg_match_all($p, $s, $m, PREG_SET_ORDER);
    echo '  set_order ', count($m), "\n";
    echo '  replace   ', preg_replace($p, '|', $s), "\n";
    echo '  limit 3   ', preg_replace($p, '|', $s, 3), "\n";
    echo '  callback  ', preg_replace_callback($p, fn($m) => '<' . $m[0] . '>', $s), "\n";
    echo '  split     ', json_encode(preg_split($p, $s)), "\n";
    echo '  split 3   ', json_encode(preg_split($p, $s, 3)), "\n";
}
var_export(preg_split('~.{3}\K~', 'abcdefghijklm', 3));
echo "\n", json_encode(preg_split('/(?<!^)(?!$)/u', "\u{e9}\u{c4}\u{df}")), "\n";
preg_match_all('/a*?/u', "\u{e9}a\u{e9}", $m, PREG_OFFSET_CAPTURE);
echo json_encode($m[0]), "\n";
--EXPECT--
/a*?/
  match_all [["",0],["a",0],["",1],["a",1],["",2],["",3],["",4],["a",4],["",5],["a",5],["",6],["",7]]
  set_order 12
  replace   |||||b|b|||||b|
  limit 3   |||abbaab
  callback  <><a><><a><>b<>b<><a><><a><>b<>
  split     ["","","","","","b","b","","","","","b",""]
  split 3   ["","","abbaab"]
~.{3}\K~
  match_all [["",3],["",6]]
  set_order 2
  replace   aab|baa|b
  limit 3   aab|baa|b
  callback  aab<>baa<>b
  split     ["aab","baa","b"]
  split 3   ["aab","baa","b"]
/(?=b)|b/
  match_all [["",2],["b",2],["",3],["b",3],["",6],["b",6]]
  set_order 6
  replace   aa||||aa||
  limit 3   aa|||baab
  callback  aa<><b><><b>aa<><b>
  split     ["aa","","","","aa","",""]
  split 3   ["aa","","baab"]
/x*/
  match_all [["",0],["",1],["",2],["",3],["",4],["",5],["",6],["",7]]
  set_order 8
  replace   |a|a|b|b|a|a|b|
  limit 3   |a|a|bbaab
  callback  <>a<>a<>b<>b<>a<>a<>b<>
  split     ["","a","a","b","b","a","a","b",""]
  split 3   ["","a","abbaab"]
array (
  0 => 'abc',
  1 => 'def',
  2 => 'ghijklm',
)
["\u00e9","\u00c4","\u00df"]
[["",0],["",2],["a",2],["",3],["",5]]
