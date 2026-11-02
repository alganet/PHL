--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
.= appends to the value its target held before the right operand's conversion ran user code
--FILE--
<?php
// php concatenates onto the string it read before converting the right
// operand; a write the conversion's user code makes to the target is lost
$mode = 0;
set_error_handler(function () use (&$v, &$mode) {
    if ($mode == 1) { echo "handler sees ", $v, "\n"; }
    if ($mode == 2) { $v = 0x123; }
    if ($mode == 3) { $v = null; }
    if ($mode == 4) { $v .= "inner"; }
});
foreach ([1, 2, 3, 4] as $mode) {
    $v = str_repeat("a", 2);
    $r = ($v .= [1]);
    var_dump($v, $r);
}

class Rewrites {
    function __toString(): string { global $g; $g = "rewritten"; return "T"; }
}
$g = str_repeat("g", 2);
$g .= new Rewrites;
var_dump($g);

$arr = ['k' => str_repeat("x", 2)];
set_error_handler(function () use (&$arr) { $arr['k'] = "R"; });
$arr['k'] .= [1];
var_dump($arr);

// a non-string target was already converted on a copy
$n = 7;
$n .= new Rewrites;
var_dump($n);
--EXPECT--
handler sees aa
string(7) "aaArray"
string(7) "aaArray"
string(7) "aaArray"
string(7) "aaArray"
string(7) "aaArray"
string(7) "aaArray"
string(7) "aaArray"
string(7) "aaArray"
string(3) "ggT"
array(1) {
  ["k"]=>
  string(7) "xxArray"
}
string(2) "7T"
