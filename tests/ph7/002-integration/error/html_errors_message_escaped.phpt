--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
html_errors escapes and links an internal function's diagnostic in its MESSAGE
--INI--
display_errors=0
log_errors=0
html_errors=1
docref_root=/manual/
--FILE--
<?php
// php_verror builds the escaped, linked text before anything sees it: the
// error handler, error_get_last(), and an exception converted from the warning.
// A user diagnostic and an engine one keep their text.
set_error_handler(function ($no, $str) { echo "handler: $str\n"; return false; });
echo hex2bin('a<c');
trigger_error('user <b>', E_USER_NOTICE);
$a = [];
echo $a['<k>'];
restore_error_handler();
@hex2bin('<<<');
echo 'last: ', error_get_last()['message'], "\n";
try {
    (new DateTimeImmutable('2020-01-01'))->modify('<bad>');
} catch (DateMalformedStringException $e) {
    echo 'exception: ', $e->getMessage(), "\n";
}
ini_set('docref_root', '');
@hex2bin('<<<');
echo 'last: ', error_get_last()['message'], "\n";
ini_set('html_errors', '0');
@hex2bin('<<<');
echo 'last: ', error_get_last()['message'], "\n";
?>
--EXPECT--
handler: hex2bin() [<a href='/manual/function.hex2bin'>function.hex2bin</a>]: Hexadecimal input string must have an even length
handler: user <b>
handler: Undefined array key "<k>"
last: hex2bin() [<a href='/manual/function.hex2bin'>function.hex2bin</a>]: Hexadecimal input string must have an even length
exception: DateTimeImmutable::modify() [<a href='/manual/datetimeimmutable.modify'>datetimeimmutable.modify</a>]: Failed to parse time string (&lt;bad&gt;) at position 0 (&lt;): Unexpected character
last: hex2bin(): Hexadecimal input string must have an even length
last: hex2bin(): Hexadecimal input string must have an even length
