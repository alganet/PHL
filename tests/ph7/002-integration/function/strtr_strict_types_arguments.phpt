--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtr() under strict_types takes only real strings for its string arguments
--FILE--
<?php declare(strict_types=1);
/* strtr() picks its overload by arity, so its string arguments are screened
 * by the function itself -- and strict mode applies there as everywhere: an
 * int, a float, a bool, a Stringable object or (for $to) null is a TypeError. */
class Str { function __toString(): string { return "a"; } }
$calls = [
    fn() => strtr("a", 5, "b"),
    fn() => strtr(5, []),
    fn() => strtr("a", "a", 5),
    fn() => strtr("a", 1.5, "b"),
    fn() => strtr("a", true, "b"),
    fn() => strtr(new Str, []),
    fn() => strtr("a", new Str, "b"),
    fn() => strtr("abc", "a", null),
    fn() => strtr("abc", "a", "x"),
    fn() => strtr("abc", ["a" => "x"]),
];
foreach ($calls as $call) {
    try {
        var_dump($call());
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECT--
strtr(): Argument #2 ($from) must be of type string, int given
strtr(): Argument #1 ($string) must be of type string, int given
strtr(): Argument #3 ($to) must be of type string, int given
strtr(): Argument #2 ($from) must be of type string, float given
strtr(): Argument #2 ($from) must be of type string, true given
strtr(): Argument #1 ($string) must be of type string, Str given
strtr(): Argument #2 ($from) must be of type string, Str given
strtr(): Argument #3 ($to) must be of type string, null given
string(3) "xbc"
string(3) "xbc"
