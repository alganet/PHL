--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
xml_parser_set_option() names an object value by its class
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// xml_parser_set_option() only WARNS about a value that is not
// string|int|bool -- and names an object by its class.
$parser = xml_parser_create();
foreach ([new ArrayObject([]), new stdClass, [1], null, 2.5] as $value) {
    var_dump(xml_parser_set_option($parser, XML_OPTION_CASE_FOLDING, $value));
}
--EXPECTF--

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, ArrayObject given in %s on line 6
bool(true)

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, stdClass given in %s on line 6
bool(true)

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, array given in %s on line 6
bool(true)

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, null given in %s on line 6
bool(true)

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, float given in %s on line 6
bool(true)
