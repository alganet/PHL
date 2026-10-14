--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
error_prepend_string and error_append_string wrap the display copy
--DESCRIPTION--
php writes error_prepend_string before every display copy it prints to the
output and error_append_string after its closing newline, in text and in
html_errors mode, fatal reports included. Both are unset by default and
settable at run time.
--INI--
display_errors=1
log_errors=0
html_errors=0
error_prepend_string="[PRE]"
error_append_string="[POST]"
--FILE--
<?php
var_dump(ini_get_all()['error_prepend_string']['global_value']);
echo "a";
echo $u;
ini_set('error_prepend_string', '<!--');
ini_set('error_append_string', '-->');
ini_set('html_errors', '1');
echo "b";
echo $v;
ini_restore('error_append_string');
throw new Exception("e");
?>
--EXPECTF--
string(5) "[PRE]"
a[PRE]
Warning: Undefined variable $u in %s on line 4
[POST]b<!--<br />
<b>Warning</b>:  Undefined variable $v in <b>%s</b> on line <b>9</b><br />
--><!--<br />
<b>Fatal error</b>:  Uncaught Exception: e in %s:11
Stack trace:
#0 {main}
  thrown in <b>%s</b> on line <b>11</b><br />
[POST]