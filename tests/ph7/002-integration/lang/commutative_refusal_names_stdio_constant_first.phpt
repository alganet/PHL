--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A commutative operator refusing a literal and STDOUT names the resource first, as php's swapped operands do
--FILE--
<?php
$cases = [
    fn() => [] * STDOUT,
    fn() => "foo" * STDERR,
    fn() => 1 & STDIN,
    fn() => [] ^ STDOUT,
    fn() => [] + STDOUT,
    fn() => 1 | new stdClass,
    fn() => 2 * PHP_INT_MAX * [],
];
foreach ($cases as $case) {
    try {
        $case();
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
Unsupported operand types: resource * array
Unsupported operand types: resource * string
Unsupported operand types: resource & int
Unsupported operand types: resource ^ array
Unsupported operand types: array + resource
Unsupported operand types: stdClass | int
Unsupported operand types: float * array
