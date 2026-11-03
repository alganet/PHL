--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
implode(), join(), number_format() and RecursiveIteratorIterator take no coercion under strict_types
--FILE--
<?php declare(strict_types=1);
/* These screen their own arguments (php words their refusals per overload),
 * so strict mode is applied there: no int, float, bool or Stringable object
 * stands in for a string, and no string or float for an int. A direct
 * implode() words its separator as `string`, join() as the whole union. */
class Str { function __toString(): string { return "-"; } }
$calls = [
    fn() => implode(1.5, [1]),
    fn() => implode(true, [1]),
    fn() => implode(new Str, [1, 2]),
    fn() => implode(null, [1]),
    fn() => join(5, [1]),
    fn() => join(new Str, [1, 2]),
    fn() => implode(",", [1, 2]),
    fn() => number_format("1"),
    fn() => number_format(1.5, "2"),
    fn() => number_format(1.5, 2.0),
    fn() => number_format(1.5, 2, 5, ","),
    fn() => number_format(1.5, 2, ".", true),
    fn() => number_format(1234.5, 1, ",", "."),
    fn() => new RecursiveIteratorIterator(new RecursiveArrayIterator([]), "1"),
    fn() => new RecursiveIteratorIterator(new RecursiveArrayIterator([]), 1.0),
    fn() => get_class(new RecursiveIteratorIterator(new RecursiveArrayIterator([]), 1)),
];
foreach ($calls as $call) {
    try {
        var_dump($call());
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECT--
implode(): Argument #1 ($separator) must be of type string, float given
implode(): Argument #1 ($separator) must be of type string, true given
implode(): Argument #1 ($separator) must be of type string, Str given
implode(): Argument #1 ($separator) must be of type string, null given
join(): Argument #1 ($separator) must be of type array|string, int given
join(): Argument #1 ($separator) must be of type array|string, Str given
string(3) "1,2"
number_format(): Argument #1 ($num) must be of type int|float, string given
number_format(): Argument #2 ($decimals) must be of type int, string given
number_format(): Argument #2 ($decimals) must be of type int, float given
number_format(): Argument #3 ($decimal_separator) must be of type ?string, int given
number_format(): Argument #4 ($thousands_separator) must be of type ?string, true given
string(7) "1.234,5"
RecursiveIteratorIterator::__construct(): Argument #2 ($mode) must be of type int, string given
RecursiveIteratorIterator::__construct(): Argument #2 ($mode) must be of type int, float given
string(25) "RecursiveIteratorIterator"
