--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
html_errors: php's HTML display copy of a diagnostic
--DESCRIPTION--
With html_errors on, the display copy is
`<br />\n<b>LABEL</b>:  MSG in <b>FILE</b> on line <b>N</b><br />\n`. The
message is HTML-escaped for an E_ERROR (an uncaught exception) or an E_PARSE,
and for a diagnostic an internal function raised; an engine diagnostic and a
user one (trigger_error()) go out as they are. The log copy is unchanged.
--INI--
html_errors=1
display_errors=1
log_errors=0
--FILE--
<?php
$x = [];
echo $x["<k>&"];
trigger_error("user <b>&amp; warn", E_USER_WARNING);
trigger_error("user notice", E_USER_NOTICE);
echo @file_get_contents("no&pe.txt") === false ? "quiet\n" : "";
echo file_get_contents("no&pe.txt") === false ? "loud\n" : "";
throw new RuntimeException("boom <x> & 'q'");
?>
--EXPECTF--
<br />
<b>Warning</b>:  Undefined array key "<k>&" in <b>%s</b> on line <b>3</b><br />
<br />
<b>Warning</b>:  user <b>&amp; warn in <b>%s</b> on line <b>4</b><br />
<br />
<b>Notice</b>:  user notice in <b>%s</b> on line <b>5</b><br />
quiet
<br />
<b>Warning</b>:  file_get_contents(no&amp;pe.txt): Failed to open stream: No such file or directory in <b>%s</b> on line <b>7</b><br />
loud
<br />
<b>Fatal error</b>:  Uncaught RuntimeException: boom &lt;x&gt; &amp; 'q' in %s:8
Stack trace:
#0 {main}
  thrown in <b>%s</b> on line <b>8</b><br />
