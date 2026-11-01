--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$a[] =& f() on a full array throws before the by-reference notice
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function produce() { return 7; }
$full = [PHP_INT_MAX => "last"];
try {
    $full[] =& produce();
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump(count($full));

$open = [];
$open[] =& produce();
var_dump($open);
--EXPECTF--
Cannot add element to the array as the next element is already occupied
int(1)

Notice: Only variables should be assigned by reference in %s on line 12
array(1) {
  [0]=>
  int(7)
}
