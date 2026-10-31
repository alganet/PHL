--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A store whose null-offset notice runs a handler that drops the array
--FILE--
<?php
set_error_handler(function () {
    $GLOBALS['a'] = null;
    return true;
});
$a[$c] = 'x';
var_dump($a);
$a[$c] .= 'x';
var_dump($a);
$a[$c][$c] = 'x';
var_dump($a);
restore_error_handler();

$b = [1];
set_error_handler(function () use (&$b) {
    $b = 'replaced';
    return true;
});
$b[$undefined] = 2;
var_dump($b);
?>
--EXPECT--
NULL
NULL
NULL
string(8) "replaced"
