--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user filter whose object cannot be built is no filter, and its exception waits for the call
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* A property default that throws fails php's object creation: the filter is
 * not made, the builtin says so and carries on, and the exception surfaces when
 * it returns. Until then php calls no userland function, so an error handler
 * hears nothing of those warnings. */
class SampleFilter extends php_user_filter {
    private $data = \FOO;
    function filter($in, $out, &$consumed, $closing): int { echo "filter ran\n"; return PSFS_PASS_ON; }
    function onClose(): void { echo "onClose\n"; }
}
stream_filter_register('sample.filter', SampleFilter::class);
try { var_dump(file_get_contents('php://filter/read=sample.filter/resource=data:,abc')); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$f = fopen('php://memory', 'w+');
try { var_dump(stream_filter_append($f, 'sample.filter')); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
fwrite($f, "x"); rewind($f); var_dump(stream_get_contents($f));
set_error_handler(function ($n, $s) { echo "handler: $s\n"; return true; });
try { var_dump(stream_filter_prepend($f, 'sample.filter')); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { var_dump(file_get_contents('php://filter/read=sample.filter/resource=data:,abc')); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump(error_get_last());
echo "end\n";
--EXPECTF--
Warning: file_get_contents(): Unable to create or locate filter "sample.filter" in %s on line 12

Warning: file_get_contents(): Unable to create filter (sample.filter) in %s on line 12
Error: Undefined constant "FOO"

Warning: stream_filter_append(): Unable to create or locate filter "sample.filter" in %s on line 14
Error: Undefined constant "FOO"
string(1) "x"
Error: Undefined constant "FOO"
Error: Undefined constant "FOO"
array(4) {
  ["type"]=>
  int(2)
  ["message"]=>
  string(73) "stream_filter_append(): Unable to create or locate filter "sample.filter""
  ["file"]=>
  string(%d) "%s"
  ["line"]=>
  int(14)
}
end
