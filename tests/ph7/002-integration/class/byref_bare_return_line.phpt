--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare return in a by-reference function is named on its own line
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function &a() {
    return;
}
function &b() {
    $x = 1;
}
function &c($f) {
    if ($f) {
        return;
    }
    return 5;
}
$r = &a();
$r = &b();
$r = &c(true);
$r = &c(false);
--EXPECTF--

Notice: Only variable references should be returned by reference in %s on line 3

Notice: Only variable references should be returned by reference in %s on line 7

Notice: Only variable references should be returned by reference in %s on line 10

Notice: Only variable references should be returned by reference in %s on line 12
