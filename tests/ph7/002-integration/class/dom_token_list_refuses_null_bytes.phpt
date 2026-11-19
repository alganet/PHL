--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\TokenList refuses a token or value holding a null byte
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r class="a b"/>');
$l = $d->documentElement->classList;
$calls = [
  'value=' => function() use ($l) { $l->value = "x\0y"; },
  'add' => fn() => $l->add("x\0"),
  'remove' => fn() => $l->remove("a\0"),
  'toggle' => fn() => $l->toggle("a\0"),
  'replace' => fn() => $l->replace("a", "c\0"),
];
foreach ($calls as $n => $f) {
  try { $f(); echo "$n: no throw\n"; }
  catch (Throwable $e) { echo "$n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo "value: ", $l->value, "\n";
// each argument is screened whole, in order
foreach ([["", "a\0"], ["a\0", ""], ["a b", "c\0"], ["ok", "d\0"]] as $args) {
  try { $l->add(...$args); echo "ok\n"; }
  catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
--EXPECT--
value=: ValueError: Value must not contain any null bytes
add: ValueError: Dom\TokenList::add(): Argument #1 must not contain any null bytes
remove: ValueError: Dom\TokenList::remove(): Argument #1 must not contain any null bytes
toggle: ValueError: Dom\TokenList::toggle(): Argument #1 ($token) must not contain any null bytes
replace: ValueError: Dom\TokenList::replace(): Argument #2 ($newToken) must not contain any null bytes
value: a b
DOMException: The empty string is not a valid token
ValueError: Dom\TokenList::add(): Argument #1 must not contain any null bytes
DOMException: The token must not contain any ASCII whitespace
ValueError: Dom\TokenList::add(): Argument #2 must not contain any null bytes
