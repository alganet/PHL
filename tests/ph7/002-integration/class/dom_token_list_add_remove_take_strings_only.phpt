--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\TokenList::add() and remove() refuse a non-string token without coercing it
--FILE--
<?php
class S { function __toString(): string { return "s"; } }
$l = Dom\XMLDocument::createFromString("<r/>")->documentElement->classList;
foreach ([["", 0], [0, ""], ["a\0", 0], [0, "a\0"], ["ok", 1.0], [new S], [[]], ["x", false], [STDIN]] as $args) {
  foreach (['add', 'remove'] as $m) {
    try { $l->$m(...$args); echo "$m ok ", $l->value, "\n"; } catch (Throwable $e) { echo "$m ", get_class($e), ": ", $e->getMessage(), "\n"; }
  }
}
try { $l->add(...['a' => 'x']); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
echo $l->value, "\n";
--EXPECT--
add DOMException: The empty string is not a valid token
remove DOMException: The empty string is not a valid token
add TypeError: Dom\TokenList::add(): Argument #1 must be of type string, int given
remove TypeError: Dom\TokenList::remove(): Argument #1 must be of type string, int given
add ValueError: Dom\TokenList::add(): Argument #1 must not contain any null bytes
remove ValueError: Dom\TokenList::remove(): Argument #1 must not contain any null bytes
add TypeError: Dom\TokenList::add(): Argument #1 must be of type string, int given
remove TypeError: Dom\TokenList::remove(): Argument #1 must be of type string, int given
add TypeError: Dom\TokenList::add(): Argument #2 must be of type string, float given
remove TypeError: Dom\TokenList::remove(): Argument #2 must be of type string, float given
add TypeError: Dom\TokenList::add(): Argument #1 must be of type string, S given
remove TypeError: Dom\TokenList::remove(): Argument #1 must be of type string, S given
add TypeError: Dom\TokenList::add(): Argument #1 must be of type string, array given
remove TypeError: Dom\TokenList::remove(): Argument #1 must be of type string, array given
add TypeError: Dom\TokenList::add(): Argument #2 must be of type string, false given
remove TypeError: Dom\TokenList::remove(): Argument #2 must be of type string, false given
add TypeError: Dom\TokenList::add(): Argument #1 must be of type string, resource given
remove TypeError: Dom\TokenList::remove(): Argument #1 must be of type string, resource given
ArgumentCountError: Dom\TokenList::add() does not accept unknown named parameters

