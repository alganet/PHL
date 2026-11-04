--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionParameter refuses a negative position as a value, and reads the whole int
--FILE--
<?php
/* A negative position is php's ValueError; one past the parameters (32-bit
 * wrap included: 4294967297 is not 1) is the ReflectionException. */
function f($a, $b) {}
foreach ([-1, -4294967295, 0, 1, 2, 4294967296, 4294967297] as $pos) {
    try {
        echo "$pos: ", (new ReflectionParameter('f', $pos))->getName(), "\n";
    } catch (Throwable $e) {
        echo "$pos: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
-1: -1: ValueError: ReflectionParameter::__construct(): Argument #2 ($param) must be greater than or equal to 0
-4294967295: -4294967295: ValueError: ReflectionParameter::__construct(): Argument #2 ($param) must be greater than or equal to 0
0: a
1: b
2: 2: ReflectionException: The parameter specified by its offset could not be found
4294967296: 4294967296: ReflectionException: The parameter specified by its offset could not be found
4294967297: 4294967297: ReflectionException: The parameter specified by its offset could not be found
