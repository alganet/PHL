--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): an object header that stops right after its class name, and one with no member count
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's object rule, once the class name and its `":` are read: with fewer
 * than two bytes from the closing quote to the end it warns a bare "Bad
 * unserialize data" and blames that quote; with no count digits it reads the
 * count as 0 -- `O:8:"stdClass"::{}` is an empty object. This engine blamed
 * the end of the input in silence, and refused the missing count. */
foreach (['O:8:"stdClass":', 'O:8:"00000000":', 'O:8:"stdClass"::{}', 'O:8:"stdClass":0:{}'] as $ohtPayload) {
    echo json_encode($ohtPayload), "\n";
    var_dump(unserialize($ohtPayload));
}
?>
--EXPECTF--
"O:8:\"stdClass\":"

Warning: Bad unserialize data in %s on line 9

Warning: unserialize(): Error at offset 13 of 15 bytes in %s on line 9
bool(false)
"O:8:\"00000000\":"

Warning: Bad unserialize data in %s on line 9

Warning: unserialize(): Error at offset 13 of 15 bytes in %s on line 9
bool(false)
"O:8:\"stdClass\"::{}"
object(stdClass)#1 (0) {
}
"O:8:\"stdClass\":0:{}"
object(stdClass)#1 (0) {
}
