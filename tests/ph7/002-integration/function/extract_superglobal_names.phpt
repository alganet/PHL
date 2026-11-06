--TEST--
extract() counts superglobal names, and at global scope overwrites the superglobal itself
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
// At global scope a superglobal is an ordinary variable of the table extract() writes;
// GLOBALS is in no table, and becomes a local nobody reads.
var_dump(extract(['_GET' => 1, 'GLOBALS' => 2, 'plain' => 3]));
var_dump($_GET, $plain);
function f() {
    // a function's table holds no superglobal: each is counted, none is visible
    var_dump(extract(['_GET' => 5, 'GLOBALS' => 6, '_SERVER' => 7]));
    var_dump($_GET);
}
f();
var_dump(extract(['_POST' => 1], EXTR_SKIP));
var_dump(extract(['_POST' => 2], EXTR_IF_EXISTS), $_POST);
var_dump(extract(['_POST' => 3], EXTR_PREFIX_SAME, 'p'), $p__POST, $_POST);
$v = 1;
var_dump(extract($GLOBALS, EXTR_SKIP));
?>
--EXPECT--
int(3)
int(1)
int(3)
int(3)
int(1)
int(0)
int(1)
int(2)
int(1)
int(3)
int(2)
int(0)
