--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parse_str(): the nesting limit warns only while errors are not displayed
--DESCRIPTION--
php drops a variable nested past max_input_nesting_level, and raises its
warning only while display_errors is off ("stderr" displays too): saying so
on screen is what php calls information disclosure. An error handler sees
it only then.
--INI--
max_input_nesting_level=1
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "handler: $msg\n"; return true; });
foreach (['1', 'stderr', '0'] as $d) {
    ini_set('display_errors', $d);
    parse_str('g[a][b]=1&h=2', $r);
    echo "display_errors=$d: ", json_encode($r), "\n";
}
?>
--EXPECT--
display_errors=1: {"h":"2"}
display_errors=stderr: {"h":"2"}
handler: parse_str(): Input variable nesting level exceeded 1. To increase the limit change max_input_nesting_level in php.ini.
display_errors=0: {"h":"2"}