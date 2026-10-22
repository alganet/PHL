--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_output_handler() converts a response from the internal encoding to the HTTP output encoding (ISO-8859-1 here): its first chunk decides by the Content-Type in force -- one matching mbstring.http_output_conv_mimetypes, or none yet -- and its last turns the conversion off; substitution and the illegal_chars count are mb_convert_encoding()'s
--INI--
output_encoding=ISO-8859-1
--FILE--
<?php
$r = [];
$h = fn($s) => bin2hex($s);
// one response: START turns conversion on, END turns it off again
$r[] = $h(mb_output_handler("caf\xc3\xa9", PHP_OUTPUT_HANDLER_START));
$r[] = $h(mb_output_handler("\xc3\xa9", PHP_OUTPUT_HANDLER_CONT));
$r[] = $h(mb_output_handler("\xe2\x82\xac \xff", PHP_OUTPUT_HANDLER_END));
$r[] = $h(mb_output_handler("\xc3\xa9", 0));
$r[] = mb_get_info("illegal_chars");
// the Content-Type in force decides at START
header("Content-Type: image/png");
$r[] = $h(mb_output_handler("\xc3\xa9", PHP_OUTPUT_HANDLER_START | PHP_OUTPUT_HANDLER_END));
header("Content-Type: TEXT/plain; charset=x");
$r[] = $h(mb_output_handler("\xc3\xa9", PHP_OUTPUT_HANDLER_START | PHP_OUTPUT_HANDLER_END));
header("Content-Type: application/xhtml+xml");
$r[] = $h(mb_output_handler("\xc3\xa9", PHP_OUTPUT_HANDLER_START | PHP_OUTPUT_HANDLER_END));
header("Content-Type: application/json");
$r[] = $h(mb_output_handler("\xc3\xa9", PHP_OUTPUT_HANDLER_START | PHP_OUTPUT_HANDLER_END));
header_remove("Content-Type");
mb_substitute_character(0x2A);
$r[] = $h(mb_output_handler("\xe2\x82\xac", PHP_OUTPUT_HANDLER_START | PHP_OUTPUT_HANDLER_END));
var_dump($r);
ob_start('mb_output_handler'); echo "z\xc3\xa9"; ob_end_flush(); echo "\n";
--EXPECT--
array(10) {
  [0]=>
  string(8) "636166e9"
  [1]=>
  string(2) "e9"
  [2]=>
  string(6) "3f203f"
  [3]=>
  string(4) "c3a9"
  [4]=>
  int(2)
  [5]=>
  string(2) "e9"
  [6]=>
  string(2) "e9"
  [7]=>
  string(2) "e9"
  [8]=>
  string(2) "e9"
  [9]=>
  string(2) "2a"
}
zé
