--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter's coercion warning names the parameter's line
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function bind(
    bool $b,
    string $s,
    int $i = 0
) {
    return 1;
}
class W {
    function __toString(): string { echo $undefinedInside; return "w"; }
}
function own(string $s) { return $s; }

bind(NAN,
     NAN);
own(new W);
$g = (function (
    bool $flag
) { yield 1; })(NAN);
foreach ($g as $v) {}
?>
--EXPECTF--

Warning: unexpected NAN value was coerced to bool in %s on line 3

Warning: unexpected NAN value was coerced to string in %s on line 4

Warning: Undefined variable $undefinedInside in %s on line 10

Warning: unexpected NAN value was coerced to bool in %s on line 18
