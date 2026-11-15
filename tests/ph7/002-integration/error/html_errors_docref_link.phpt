--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
html_errors with docref_root links an internal function's warning to its manual page
--INI--
display_errors=1
log_errors=0
html_errors=1
docref_root=/manual/
docref_ext=.html
--FILE--
<?php
// php_verror: after the escaped origin comes [<a href='ROOT function.NAME EXT'>...</a>],
// the name lowercased with `_` as `-`; an engine or a user diagnostic has none.
var_dump(unserialize('x'));
echo hex2bin('abc');
$a = [];
echo $a['k'];
trigger_error('user <b>', E_USER_WARNING);
var_dump(ini_get('docref_root'), ini_get('docref_ext'));
ini_set('docref_root', '');
echo hex2bin('abc');
ini_set('html_errors', '0');
ini_set('docref_root', '/manual/');
echo hex2bin('abc');
?>
--EXPECTF--
<br />
<b>Warning</b>:  unserialize() [<a href='/manual/function.unserialize.html'>function.unserialize.html</a>]: Error at offset 0 of 1 bytes in <b>%s</b> on line <b>4</b><br />
bool(false)
<br />
<b>Warning</b>:  hex2bin() [<a href='/manual/function.hex2bin.html'>function.hex2bin.html</a>]: Hexadecimal input string must have an even length in <b>%s</b> on line <b>5</b><br />
<br />
<b>Warning</b>:  Undefined array key "k" in <b>%s</b> on line <b>7</b><br />
<br />
<b>Warning</b>:  user <b> in <b>%s</b> on line <b>8</b><br />
string(8) "/manual/"
string(5) ".html"
<br />
<b>Warning</b>:  hex2bin(): Hexadecimal input string must have an even length in <b>%s</b> on line <b>11</b><br />

Warning: hex2bin(): Hexadecimal input string must have an even length in %s on line 14
