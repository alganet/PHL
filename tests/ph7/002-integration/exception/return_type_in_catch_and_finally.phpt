--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return in a catch or finally body is checked against the return type
--FILE--
<?php
function fromFinally(): array { try { } finally { return 1; } }
function fromCatch(): array { try { throw new Exception("e"); } catch (Exception $e) { return 1; } }
function overThrow(): int { try { throw new Exception("in flight"); } finally { return "a"; } }
function coerced(): int { try { throw new Exception; } catch (Exception) { return "5"; } }
function caughtInside(): array {
    try {
        try { } finally { return 1; }
    } catch (TypeError $e) {
        echo "caught inside: ", $e->getMessage(), "\n";
        return [];
    }
}
function nullable(): ?int { try { throw new Exception; } catch (Exception) { return null; } }
function gen(): Generator { try { throw new Exception; } catch (Exception) { return 5; } yield 1; }

foreach (['fromFinally', 'fromCatch', 'overThrow'] as $f) {
    try {
        $f();
    } catch (TypeError $e) {
        $p = $e->getPrevious();
        echo $e->getMessage(), " (line ", $e->getLine(), ")", $p ? ", previous: " . $p->getMessage() : "", "\n";
    }
}
var_dump(coerced(), caughtInside(), nullable());
$g = gen();
$g->current();
var_dump($g->getReturn());
?>
--EXPECT--
fromFinally(): Return value must be of type array, int returned (line 2)
fromCatch(): Return value must be of type array, int returned (line 3)
overThrow(): Return value must be of type int, string returned (line 4), previous: in flight
caught inside: caughtInside(): Return value must be of type array, int returned
int(5)
array(0) {
}
NULL
int(5)
