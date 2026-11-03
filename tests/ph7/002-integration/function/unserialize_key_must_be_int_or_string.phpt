--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): an array or object key must be an int or a string; anything else fails the payload
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php reads a container's key with no var_hash: the rules that need one
 * refuse (`O:`, `C:`, `E:` at the key's start, `r:`/`R:` past their token,
 * `a:` just past its '{'), and a key that parses but is neither an int nor a
 * string (`d:`, `b:`, `N;`) is refused just past its token. This engine took
 * any value as a key and keyed it by its string form -- "Array", "Object",
 * "1", "" -- accepting payloads php rejects. */
$ukiPayloads = [
    'a:1:{d:1.5;i:1;}',
    'a:1:{b:1;i:1;}',
    'a:1:{N;i:1;}',
    'a:1:{a:0:{}i:1;}',
    'a:1:{a:1:{i:0;i:1;}i:1;}',
    'a:1:{O:8:"stdClass":0:{}i:1;}',
    'a:2:{i:0;i:1;r:1;i:1;}',
    'a:2:{i:0;i:1;R:1;i:1;}',
    'a:1:{E:3:"A:B";i:1;}',
    'O:8:"stdClass":1:{a:0:{}i:1;}',
    'O:8:"stdClass":1:{i:5;s:1:"v";}',
    'a:2:{i:7;s:1:"x";s:1:"k";b:0;}',
];
foreach ($ukiPayloads as $ukiPayload) {
    echo json_encode($ukiPayload), "\n";
    var_dump(unserialize($ukiPayload));
}
?>
--EXPECTF--
"a:1:{d:1.5;i:1;}"

Warning: unserialize(): Error at offset 11 of 16 bytes in %s on line 24
bool(false)
"a:1:{b:1;i:1;}"

Warning: unserialize(): Error at offset 9 of 14 bytes in %s on line 24
bool(false)
"a:1:{N;i:1;}"

Warning: unserialize(): Error at offset 7 of 12 bytes in %s on line 24
bool(false)
"a:1:{a:0:{}i:1;}"

Warning: unserialize(): Error at offset 10 of 16 bytes in %s on line 24
bool(false)
"a:1:{a:1:{i:0;i:1;}i:1;}"

Warning: unserialize(): Error at offset 10 of 24 bytes in %s on line 24
bool(false)
"a:1:{O:8:\"stdClass\":0:{}i:1;}"

Warning: unserialize(): Error at offset 5 of 29 bytes in %s on line 24
bool(false)
"a:2:{i:0;i:1;r:1;i:1;}"

Warning: unserialize(): Error at offset 17 of 22 bytes in %s on line 24
bool(false)
"a:2:{i:0;i:1;R:1;i:1;}"

Warning: unserialize(): Error at offset 17 of 22 bytes in %s on line 24
bool(false)
"a:1:{E:3:\"A:B\";i:1;}"

Warning: unserialize(): Error at offset 5 of 20 bytes in %s on line 24
bool(false)
"O:8:\"stdClass\":1:{a:0:{}i:1;}"

Warning: unserialize(): Error at offset 23 of 29 bytes in %s on line 24
bool(false)
"O:8:\"stdClass\":1:{i:5;s:1:\"v\";}"
object(stdClass)#1 (1) {
  ["5"]=>
  string(1) "v"
}
"a:2:{i:7;s:1:\"x\";s:1:\"k\";b:0;}"
array(2) {
  [7]=>
  string(1) "x"
  ["k"]=>
  bool(false)
}
