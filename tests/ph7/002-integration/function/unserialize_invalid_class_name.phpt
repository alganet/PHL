--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() of an object whose class name holds a byte no class name may hold fails at the value's start
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php checks a payload's class name byte by byte before any lookup (only
 * 0-9 a-z A-Z _ \ and bytes from 0x80), and never finds an anonymous class by
 * its NUL-bearing name: such a payload fails at the start of the value, with
 * or without allowed_classes. This engine looked the name up as written -- an
 * anonymous class's payload came back as that class -- or built the carrier. */
$icnAnon = new class {};
$icnName = get_class($icnAnon);
$icnPayloads = [
    'O:' . strlen($icnName) . ':"' . $icnName . '":0:{}',
    'O:3:"a b":0:{}',
    'O:3:"$ab":0:{}',
    'a:1:{i:0;O:3:"a-b":0:{}}',
    'O:2:"9z":0:{}',
];
foreach ($icnPayloads as $icnI => $icnPayload) {
    echo "payload $icnI\n";
    var_dump(unserialize($icnPayload));
    var_dump(unserialize($icnPayload, ['allowed_classes' => false]));
}
?>
--EXPECTF--
payload 0

Warning: unserialize(): Error at offset 0 of %d bytes in %s on line 18
bool(false)

Warning: unserialize(): Error at offset 0 of %d bytes in %s on line 19
bool(false)
payload 1

Warning: unserialize(): Error at offset 0 of 14 bytes in %s on line 18
bool(false)

Warning: unserialize(): Error at offset 0 of 14 bytes in %s on line 19
bool(false)
payload 2

Warning: unserialize(): Error at offset 0 of 14 bytes in %s on line 18
bool(false)

Warning: unserialize(): Error at offset 0 of 14 bytes in %s on line 19
bool(false)
payload 3

Warning: unserialize(): Error at offset 9 of 24 bytes in %s on line 18
bool(false)

Warning: unserialize(): Error at offset 9 of 24 bytes in %s on line 19
bool(false)
payload 4
object(__PHP_Incomplete_Class)#2 (1) {
  ["__PHP_Incomplete_Class_Name"]=>
  string(2) "9z"
}
object(__PHP_Incomplete_Class)#2 (1) {
  ["__PHP_Incomplete_Class_Name"]=>
  string(2) "9z"
}
