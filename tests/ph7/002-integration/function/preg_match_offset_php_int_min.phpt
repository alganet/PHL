--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_match refuses an offset of PHP_INT_MIN
--FILE--
<?php
// preg_match() and preg_match_all() refuse an $offset of PHP_INT_MIN -- the one
// negative offset that cannot be counted back from the end -- with a
// ValueError, once the pattern has compiled and before $matches is touched.
// Every other negative offset counts back, stopping at the start.
foreach (['preg_match', 'preg_match_all'] as $fn) {
    $m = ['untouched'];
    try {
        $fn('/\w+/', 'hello world', $m, 0, PHP_INT_MIN);
    } catch (ValueError $e) {
        echo $e->getMessage(), "\n";
    }
    echo '  ', json_encode($m), "\n";
    var_dump($fn('/\w+/', 'hello world', $m, 0, PHP_INT_MIN + 1), json_encode($m));
    var_dump($fn('/\w+/', 'hello world', $m, 0, -5), json_encode($m));
    var_dump(@$fn('/(/', 'x', $m, 0, PHP_INT_MIN));
}
--EXPECT--
preg_match(): Argument #5 ($offset) must be greater than -9223372036854775808
  ["untouched"]
int(1)
string(9) "["hello"]"
int(1)
string(9) "["world"]"
bool(false)
preg_match_all(): Argument #5 ($offset) must be greater than -9223372036854775808
  ["untouched"]
int(2)
string(19) "[["hello","world"]]"
int(1)
string(11) "[["world"]]"
bool(false)
