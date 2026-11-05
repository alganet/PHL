--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
filter_var_array() warns about an unknown filter id only for a key the input has
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// A definition whose filter id php does not have warns when its key is
// filtered -- a key the input lacks is answered NULL without a word -- and the
// value then goes through the default filter.
$input = ['present' => '12', 'array_form' => '34'];
var_dump(filter_var_array($input, [
    'present' => 31337,
    'absent' => 31338,
    'array_form' => ['filter' => 31339],
    'absent_array_form' => ['filter' => 31340],
]));
var_dump(filter_var_array($input, ['absent' => 31341], false));
--EXPECTF--

Warning: filter_var_array(): Unknown filter with ID 31337 in %s on line 6
array(4) {
  ["present"]=>
  string(2) "12"
  ["absent"]=>
  NULL
  ["array_form"]=>
  string(2) "34"
  ["absent_array_form"]=>
  NULL
}
array(0) {
}
