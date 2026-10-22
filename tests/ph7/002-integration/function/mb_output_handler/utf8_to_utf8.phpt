--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_output_handler() with no output_encoding converts UTF-8 to UTF-8: nothing changes but malformed bytes, which are substituted and counted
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
  string(10) "636166c3a9"
  [1]=>
  string(4) "c3a9"
  [2]=>
  string(10) "e282ac203f"
  [3]=>
  string(4) "c3a9"
  [4]=>
  int(1)
  [5]=>
  string(4) "c3a9"
  [6]=>
  string(4) "c3a9"
  [7]=>
  string(4) "c3a9"
  [8]=>
  string(4) "c3a9"
  [9]=>
  string(6) "e282ac"
}
zé
