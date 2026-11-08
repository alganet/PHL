--TEST--
html_errors shows an internal diagnostic's invalid UTF-8 as U+FFFD, as php's escape_html retry does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=1
--FILE--
<?php
foreach (["\xfc\x63", "\xe2\x82x<", "\xe2\x82", "\xf0\x9f\x98x", "\xc3", "\x80\x80a&", "\xed\xa0\x80", "ok\xc3\xa9\"", "\xf4\x90\x80\x80"] as $n) {
    fopen("/nonexistent/$n", "r");
}
--EXPECTF--
<br />
<b>Warning</b>:  fopen(/nonexistent/�c): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/�x&lt;): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/�): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/�x): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/�): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/��a&amp;): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/�): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/oké&quot;): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  fopen(/nonexistent/�): Failed to open stream: No such file or directory in <b>%s</b> on line <b>3</b><br />
