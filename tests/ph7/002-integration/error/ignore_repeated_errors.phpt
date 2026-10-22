--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ignore_repeated_errors keeps a diagnostic that repeats the last one out of the display and out of error_get_last()
--DESCRIPTION--
php's default error processing compares a diagnostic with the one it recorded
last. With ignore_repeated_errors on, the same message raised at the same file
and line is neither displayed, logged nor recorded. With ignore_repeated_source
also on, the same message from anywhere is held back. error_clear_last() forgets
the last one. A user handler is still called every time, since the rule lives
in the default path. Both directives were unknown here.
--INI--
display_errors=stderr
log_errors=0
--FILE--
<?php
function w() { echo $undefined1; }
function last() { $e = error_get_last(); echo "  last: ", $e ? "{$e['message']} @{$e['line']}" : 'none', "\n"; }
echo "off:\n"; w(); w(); last();
ini_set('ignore_repeated_errors', '1');
echo "same line:\n"; w(); w(); last();
echo "other line:\n"; echo $undefined1; last();
echo "same again:\n"; w(); last();
ini_set('ignore_repeated_source', '1');
echo "source ignored:\n"; echo $undefined1; w(); last();
echo "after clear:\n"; error_clear_last(); w(); last();
echo "other message:\n"; echo $undefined2; w(); last();
echo "suppressed:\n"; @w(); w(); last();
echo "user handler:\n"; set_error_handler(function ($n, $m, $f, $l) { echo "  handler: $m @$l\n"; return false; }); w(); w(); last();
restore_error_handler();
trigger_error("custom", E_USER_NOTICE); trigger_error("custom", E_USER_NOTICE); last();
var_dump(ini_get('ignore_repeated_errors'), ini_get_all()['ignore_repeated_source']['access']);

?>
--EXPECTF--
off:
Warning: Undefined variable $undefined1 in %s on line 2
Warning: Undefined variable $undefined1 in %s on line 2
  last: Undefined variable $undefined1 @2
same line:
  last: Undefined variable $undefined1 @2
other line:
Warning: Undefined variable $undefined1 in %s on line 7
  last: Undefined variable $undefined1 @7
same again:
Warning: Undefined variable $undefined1 in %s on line 2
  last: Undefined variable $undefined1 @2
source ignored:
  last: Undefined variable $undefined1 @2
after clear:
Warning: Undefined variable $undefined1 in %s on line 2
  last: Undefined variable $undefined1 @2
other message:
Warning: Undefined variable $undefined2 in %s on line 12
Warning: Undefined variable $undefined1 in %s on line 2
  last: Undefined variable $undefined1 @2
suppressed:
  last: Undefined variable $undefined1 @2
user handler:
  handler: Undefined variable $undefined1 @2
  handler: Undefined variable $undefined1 @2
  last: Undefined variable $undefined1 @2
Notice: custom in %s on line 16
  last: custom @16
string(1) "1"
int(7)
