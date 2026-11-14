--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg's loops over one long subject: every match, and a bad subject still refused
--DESCRIPTION--
A /u subject is validated once, not at every step of the loop (the per-step
check made each loop quadratic), and each match's temporaries are released at
once; the answers are the same, and an invalid subject -- however long, and
wherever the bad byte is -- is still php's PREG_BAD_UTF8_ERROR.
--FILE--
<?php
$s = str_repeat("aé日", 50000);
var_dump(preg_match_all('/a/u', $s, $m), count($m[0]), $m[0][49999]);
var_dump(strlen(preg_replace('/é/u', 'e', $s)), count(preg_split('/日/u', $s)));
$n = 0;
var_dump(strlen(preg_replace_callback('/a(é)/u', function ($x) use (&$n) { $n++; return $x[1]; }, $s)), $n);
var_dump(preg_match_all('/(?=日)/u', $s), count(preg_split('//u', substr($s, 0, 60), -1, PREG_SPLIT_NO_EMPTY)));
var_dump(preg_match_all('/\w/', str_repeat('ab-', 40000)), preg_match_all('/x*/u', str_repeat('é', 1000)));
foreach (["aaa\xff", "\xffaaa", str_repeat('a', 100000) . "\xc3", str_repeat('é', 3000) . "\x80"] as $bad) {
    var_dump(preg_match_all('/a/u', $bad), preg_last_error() === PREG_BAD_UTF8_ERROR, preg_replace('/a/u', 'b', $bad), preg_split('/a/u', $bad));
}
?>
--EXPECT--
int(50000)
int(50000)
string(1) "a"
int(250000)
int(50001)
int(250000)
int(50000)
int(50000)
int(30)
int(80000)
int(1001)
bool(false)
bool(true)
NULL
bool(false)
bool(false)
bool(true)
NULL
bool(false)
bool(false)
bool(true)
NULL
bool(false)
bool(false)
bool(true)
NULL
bool(false)
