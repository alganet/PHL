--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compound assignment to a missing key whose warning throws leaves the array unchanged
--FILE--
<?php
set_error_handler(function ($no, $msg) {
    throw new RuntimeException($msg);
});

$list = [];
try {
    $list[3] .= "tail";
} catch (RuntimeException $e) {
    echo "caught: ", $e->getMessage(), "\n";
}
try {
    $list["n"] += 2;
} catch (RuntimeException $e) {
    echo "caught: ", $e->getMessage(), "\n";
}
try {
    $list[9]++;
} catch (RuntimeException $e) {
    echo "caught: ", $e->getMessage(), "\n";
}
var_dump($list);

try {
    $GLOBALS["fresh"] .= "x";
} catch (RuntimeException $e) {
    echo "caught: ", $e->getMessage(), "\n";
}
var_dump(array_key_exists("fresh", $GLOBALS));

restore_error_handler();
set_error_handler(function ($no, $msg) {
    echo "noted: $msg\n";
    return true;
});
$list[3] .= "tail";
var_dump($list);
--EXPECT--
caught: Undefined array key 3
caught: Undefined array key "n"
caught: Undefined array key 9
array(0) {
}
caught: Undefined global variable $fresh
bool(false)
noted: Undefined array key 3
array(1) {
  [3]=>
  string(4) "tail"
}
