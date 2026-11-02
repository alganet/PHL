--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator delegating to one that threw into another delegator gets ClosedGeneratorException
--FILE--
<?php
function source() {
    yield 1;
    throw new RuntimeException("source failed");
}
function relay($name, $g) {
    try {
        $r = yield from $g;
        echo "$name got ", var_export($r, true), "\n";
    } catch (Throwable $e) {
        echo "$name caught ", get_class($e), ": ", $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
    yield "$name after";
}
// the second relay notices on next()
$s = source();
$a = relay("a", $s);
$b = relay("b", $s);
var_dump($a->current(), $b->current());
$a->next();
var_dump($a->current());
$b->next();
var_dump($b->current());

// ...and on current(), valid() and key() too, before any advance
foreach (["current", "valid", "key"] as $ask) {
    $s = source();
    $a = relay("a", $s);
    $b = relay("b", $s);
    $a->current();
    $b->current();
    $a->next();
    echo "$ask: ";
    var_dump($b->$ask());
}
?>
--EXPECT--
int(1)
int(1)
a caught RuntimeException: source failed (line 4)
string(7) "a after"
b caught ClosedGeneratorException: Generator yielded from aborted, no return value available (line 8)
NULL
a caught RuntimeException: source failed (line 4)
current: b caught ClosedGeneratorException: Generator yielded from aborted, no return value available (line 8)
string(7) "b after"
a caught RuntimeException: source failed (line 4)
valid: b caught ClosedGeneratorException: Generator yielded from aborted, no return value available (line 8)
bool(true)
a caught RuntimeException: source failed (line 4)
key: b caught ClosedGeneratorException: Generator yielded from aborted, no return value available (line 8)
int(0)
