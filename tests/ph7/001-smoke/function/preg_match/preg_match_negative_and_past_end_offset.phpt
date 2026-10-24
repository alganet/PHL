--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_match() and preg_match_all() count a negative $offset from the end, and answer false for one past the end
--FILE--
<?php
/* $offset counts back from the end of the subject when it is negative and
 * stops at its start; one that lands past the end is false with
 * PREG_INTERNAL_ERROR, $matches reset to an empty array -- for preg_match_all()
 * as for preg_match(). */
foreach (['preg_match', 'preg_match_all'] as $poFn) {
    foreach ([[0, ''], [1, ''], [2, 'ab'], [3, 'ab'], [-1, 'ab'], [-2, 'ab'], [-5, 'ab'], [-1, '']] as [$poOff, $poSub]) {
        $poM = ['stale'];
        $poR = $poFn('/x*/', $poSub, $poM, 0, $poOff);
        echo "$poFn $poOff ", json_encode($poSub), ' ', var_export($poR, true), ' ', json_encode($poM), ' ', preg_last_error_msg(), "\n";
    }
}
var_dump(preg_match('/b/', 'abcb', $poM, PREG_OFFSET_CAPTURE, -2), $poM);
?>
--EXPECT--
preg_match 0 "" 1 [""] No error
preg_match 1 "" false [] Internal error
preg_match 2 "ab" 1 [""] No error
preg_match 3 "ab" false [] Internal error
preg_match -1 "ab" 1 [""] No error
preg_match -2 "ab" 1 [""] No error
preg_match -5 "ab" 1 [""] No error
preg_match -1 "" 1 [""] No error
preg_match_all 0 "" 1 [[""]] No error
preg_match_all 1 "" false [] Internal error
preg_match_all 2 "ab" 1 [[""]] No error
preg_match_all 3 "ab" false [] Internal error
preg_match_all -1 "ab" 2 [["",""]] No error
preg_match_all -2 "ab" 3 [["","",""]] No error
preg_match_all -5 "ab" 3 [["","",""]] No error
preg_match_all -1 "" 1 [[""]] No error
int(1)
array(1) {
  [0]=>
  array(2) {
    [0]=>
    string(1) "b"
    [1]=>
    int(3)
  }
}
