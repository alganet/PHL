--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_match_all keys its MARK array by match number
--FILE--
<?php
// Under PREG_PATTERN_ORDER, preg_match_all()'s "MARK" array is keyed by the
// number of the match that passed the mark: a match down an unmarked branch
// leaves a gap rather than shifting the later marks down. With no mark at all
// there is no "MARK" key.
$re = '/_(a)(*MARK:A)_|_(b)_|_(c)(*MARK:C)_|_(d)(*MARK:D)_/';
var_dump(preg_match_all($re, '_a__b__c__b__d_', $m));
var_dump($m['MARK']);
preg_match_all($re, '_b__b__c_', $m);
var_dump($m['MARK']);
preg_match_all($re, '_b__b_', $m);
var_dump(array_key_exists('MARK', $m));
preg_match_all($re, '_a__b__c_', $m, PREG_SET_ORDER);
var_dump(array_map(fn($s) => $s['MARK'] ?? null, $m));
--EXPECT--
int(5)
array(3) {
  [0]=>
  string(1) "A"
  [2]=>
  string(1) "C"
  [4]=>
  string(1) "D"
}
array(1) {
  [2]=>
  string(1) "C"
}
bool(false)
array(3) {
  [0]=>
  string(1) "A"
  [1]=>
  NULL
  [2]=>
  string(1) "C"
}
