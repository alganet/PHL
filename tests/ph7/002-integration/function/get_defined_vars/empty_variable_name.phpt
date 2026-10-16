--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_defined_vars() in a function lists the variable named ""
--DESCRIPTION--
`$$e = 5` with `$e = ''` defines a variable whose name is the empty string, and
php's get_defined_vars() lists it like any other. This engine read and wrote it
but left it out of a function's answer.
--FILE--
<?php
/* The variable named "" -- `$$e` with `$e = ''`, or `${''}` -- is a variable like
 * any other: a function's get_defined_vars() lists it, after the ones its body
 * spells, and the global scope's does too. */
function local() {
    $e = '';
    $$e = 5;
    $after = 1;
    ${''} .= '!';
    return get_defined_vars();
}
var_dump(local());
$e = '';
$$e = 7;
$g = get_defined_vars();
var_dump(array_key_exists('', $g), $g['']);
?>
--EXPECT--
array(3) {
  ["e"]=>
  string(0) ""
  ["after"]=>
  int(1)
  [""]=>
  string(2) "5!"
}
bool(true)
int(7)
