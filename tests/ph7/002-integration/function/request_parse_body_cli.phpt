--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
request_parse_body() screens its options and refuses a CLI request, as php does
--DESCRIPTION--
php 8.4's request_parse_body() screens $options first -- an integer or empty
key, a key that is none of the five upload directives and a value that is
neither a string (read as an ini quantity, warning on a bad one) nor an int
are ValueErrors -- and then asks the request for its content type, which the
CLI never has: RequestParseBodyException, Core's Exception subclass. Here the
function and the class did not exist.
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
var_dump(function_exists('request_parse_body'), class_exists('RequestParseBodyException'), get_parent_class('RequestParseBodyException'));
foreach ([null, [], ['post_max_size' => '1M'], ['POST_MAX_SIZE' => 1024], ['bogus' => 1], ['max_input_vars' => 'x'], [1 => 2], ['' => 1], ['upload_max_filesize' => [1]], ['max_file_uploads' => 1.5], ['max_multipart_body_parts' => true], ['max_file_uploads' => null], ['post_max_size' => '1Q', 'zz' => 1], ['zz' => 1, 'post_max_size' => '1Q']] as $o) {
  try { var_dump(request_parse_body($o)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), " code=", $e->getCode(), "\n"; }
}
try { request_parse_body('x'); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { request_parse_body([], 1); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { request_parse_body(); } catch (RequestParseBodyException $e) { echo "caught ", $e->getLine(), " ", $e instanceof Exception ? 'Exception' : 'Error', "\n"; }
echo new ReflectionFunction('request_parse_body');
$c = (new ReflectionExtension('Core'))->getClassNames(); $i = array_search('RequestParseBodyException', $c); var_dump($c[$i - 1], $c[$i + 1]);
$f = get_extension_funcs('standard'); $i = array_search('request_parse_body', $f); var_dump($f[$i - 1]);
var_dump((new ReflectionClass('RequestParseBodyException'))->getExtensionName(), (new ReflectionClass('RequestParseBodyException'))->isFinal());

--EXPECTF--
bool(true)
bool(true)
string(9) "Exception"
RequestParseBodyException: Request does not provide a content type code=0
RequestParseBodyException: Request does not provide a content type code=0
RequestParseBodyException: Request does not provide a content type code=0
RequestParseBodyException: Request does not provide a content type code=0
ValueError: Invalid key "bogus" in $options argument code=0

Warning: Invalid quantity "x": no valid leading digits, interpreting as "0" for backwards compatibility in %s on line 4
RequestParseBodyException: Request does not provide a content type code=0
ValueError: Invalid integer key in $options argument code=0
ValueError: Invalid empty string key in $options argument code=0
ValueError: Invalid array value in $options argument code=0
ValueError: Invalid float value in $options argument code=0
ValueError: Invalid true value in $options argument code=0
ValueError: Invalid null value in $options argument code=0

Warning: Invalid quantity "1Q": unknown multiplier "Q", interpreting as "1" for backwards compatibility in %s on line 4
ValueError: Invalid key "zz" in $options argument code=0
ValueError: Invalid key "zz" in $options argument code=0
TypeError: request_parse_body(): Argument #1 ($options) must be of type ?array, string given
ArgumentCountError: request_parse_body() expects at most 1 argument, 2 given
caught 8 Exception
Function [ <internal:standard> function request_parse_body ] {

  - Parameters [1] {
    Parameter #0 [ <optional> ?array $options = null ]
  }
  - Return [ array ]
}
string(19) "UnhandledMatchError"
string(7) "Closure"
string(32) "http_clear_last_response_headers"
string(4) "Core"
bool(false)
