--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): where a bad element count, an overflowing length or a missing '}' is blamed
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's error offset is where its parser stopped, not the value's start:
 * - a container whose declared elements were all read and no '}' follows:
 *   the place the '}' was due;
 * - an `a:` count larger than half the bytes after its '{' could hold (php's
 *   IS_FAKE_ELEM_COUNT), or past int64 ("Numerical result out of range" first):
 *   just after the '{';
 * - an `O:` count that is negative or fake by the same measure, counted from
 *   the class name's closing quote: the end of the count's digits;
 * - an `s:`/`O:` length too long for any number: the length's digits.
 * This engine reported offset 0 for every one of them. */
$uecPayloads = [
    'a:1:{i:0;i:1;',
    'a:1:{i:0;i:1;x',
    'a:0:{',
    'O:1:"A":1:{s:1:"a";i:1;',
    'a:100:{i:0;i:1;}',
    'a:8:{i:0;i:1;}',
    'a:2:{i:0;i:1;}',
    'a:99999999999999999999:{}',
    'O:8:"stdClass":100:{s:1:"a";i:1;}',
    'O:8:"stdClass":9:{}',
    'O:8:"stdClass":-1:{}',
    'O:8:"stdClass":99999999999999999999:{}',
    's:99999999999999999999:"a";',
    's:4294967296:"a";',
    'O:99999999999999999999:"A":0:{}',
];
foreach ($uecPayloads as $uecPayload) {
    echo json_encode($uecPayload), "\n";
    var_dump(unserialize($uecPayload));
}
?>
--EXPECTF--
"a:1:{i:0;i:1;"

Warning: unserialize(): Error at offset 13 of 13 bytes in %s on line 31
bool(false)
"a:1:{i:0;i:1;x"

Warning: unserialize(): Error at offset 13 of 14 bytes in %s on line 31
bool(false)
"a:0:{"

Warning: unserialize(): Error at offset 5 of 5 bytes in %s on line 31
bool(false)
"O:1:\"A\":1:{s:1:\"a\";i:1;"

Warning: unserialize(): Error at offset 23 of 23 bytes in %s on line 31
bool(false)
"a:100:{i:0;i:1;}"

Warning: unserialize(): Error at offset 7 of 16 bytes in %s on line 31
bool(false)
"a:8:{i:0;i:1;}"

Warning: unserialize(): Error at offset 5 of 14 bytes in %s on line 31
bool(false)
"a:2:{i:0;i:1;}"

Warning: unserialize(): Unexpected end of serialized data in %s on line 31

Warning: unserialize(): Error at offset 13 of 14 bytes in %s on line 31
bool(false)
"a:99999999999999999999:{}"

Warning: unserialize(): Numerical result out of range in %s on line 31

Warning: unserialize(): Error at offset 24 of 25 bytes in %s on line 31
bool(false)
"O:8:\"stdClass\":100:{s:1:\"a\";i:1;}"

Warning: unserialize(): Error at offset 18 of 33 bytes in %s on line 31
bool(false)
"O:8:\"stdClass\":9:{}"

Warning: unserialize(): Error at offset 16 of 19 bytes in %s on line 31
bool(false)
"O:8:\"stdClass\":-1:{}"

Warning: unserialize(): Error at offset 17 of 20 bytes in %s on line 31
bool(false)
"O:8:\"stdClass\":99999999999999999999:{}"

Warning: unserialize(): Numerical result out of range in %s on line 31

Warning: unserialize(): Error at offset 35 of 38 bytes in %s on line 31
bool(false)
"s:99999999999999999999:\"a\";"

Warning: unserialize(): Error at offset 2 of 27 bytes in %s on line 31
bool(false)
"s:4294967296:\"a\";"

Warning: unserialize(): Error at offset 2 of 17 bytes in %s on line 31
bool(false)
"O:99999999999999999999:\"A\":0:{}"

Warning: unserialize(): Error at offset 2 of 31 bytes in %s on line 31
bool(false)
