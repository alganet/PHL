--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference function verifies its return type before the variable-reference notice
--FILE--
<?php
set_error_handler(function ($no, $msg, $file, $line) { echo "notice at line $line: $msg\n"; return true; });
function &refused(): array { return null; }
function &coerced(): int { return "5"; }
function &nullable(): ?array { return null; }
function &untyped() { return 1 + 1; }

try {
    $a = refused();
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump(coerced(), nullable(), untyped());
?>
--EXPECT--
refused(): Return value must be of type array, null returned
notice at line 4: Only variable references should be returned by reference
notice at line 5: Only variable references should be returned by reference
notice at line 6: Only variable references should be returned by reference
int(5)
NULL
int(2)
