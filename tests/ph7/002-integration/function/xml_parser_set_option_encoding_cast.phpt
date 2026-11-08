--TEST--
xml_parser_set_option() converts a target encoding to a string php's way before looking it up
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Enc { function __toString(): string { return 'US-ASCII'; } }
$p = xml_parser_create();
foreach ([[], new stdClass, new Enc, 'utf-8', 'nope'] as $v) {
    try {
        var_dump(xml_parser_set_option($p, XML_OPTION_TARGET_ENCODING, $v), xml_parser_get_option($p, XML_OPTION_TARGET_ENCODING));
    } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
--EXPECTF--

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, array given in %s on line 6

Warning: Array to string conversion in %s on line 6
ValueError: xml_parser_set_option(): Argument #3 ($value) is not a supported target encoding

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, stdClass given in %s on line 6
Error: Object of class stdClass could not be converted to string

Warning: xml_parser_set_option(): Argument #3 ($value) must be of type string|int|bool, Enc given in %s on line 6
bool(true)
string(8) "US-ASCII"
bool(true)
string(5) "UTF-8"
ValueError: xml_parser_set_option(): Argument #3 ($value) is not a supported target encoding
