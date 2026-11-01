--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Writing through an uninitialized typed property answers php's error for the write
--FILE--
<?php
class Part { public int $count = 1; public array $items = []; }
class Holder {
    public Part $plain;
    public readonly Part $fixed;
}

function attempt(string $label, callable $step): void {
    try {
        $step(new Holder());
        echo "$label: done\n";
    } catch (Error $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}

attempt("plain assign", function ($h) { $h->plain->count = 2; });
attempt("plain compound", function ($h) { $h->plain->count += 2; });
attempt("plain increment", function ($h) { $h->plain->count++; });
attempt("fixed assign", function ($h) { $h->fixed->count = 2; });
attempt("fixed append", function ($h) { $h->fixed->items[] = 2; });
attempt("fixed reference", function ($h) { $r = &$h->fixed->count; });
attempt("fixed compound", function ($h) { $h->fixed->count -= 1; });
--EXPECT--
plain assign: Attempt to assign property "count" on null
plain compound: Typed property Holder::$plain must not be accessed before initialization
plain increment: Typed property Holder::$plain must not be accessed before initialization
fixed assign: Cannot indirectly modify readonly property Holder::$fixed
fixed append: Cannot indirectly modify readonly property Holder::$fixed
fixed reference: Cannot indirectly modify readonly property Holder::$fixed
fixed compound: Typed property Holder::$fixed must not be accessed before initialization
