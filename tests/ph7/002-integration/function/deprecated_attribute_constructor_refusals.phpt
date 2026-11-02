--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\Deprecated] and #[\NoDiscard] arguments their constructors refuse throw instead of the diagnostic
--FILE--
<?php
// php constructs #[\Deprecated] and #[\NoDiscard] before it reads them, so
// the constructor's refusals replace the diagnostic
class Label { function __toString(): string { return "use label()"; } }

#[\Deprecated([])]
function a() {}
#[\Deprecated(since: \Random\IntervalBoundary::OpenOpen)]
function b() {}
#[\Deprecated("m", "1.0", "extra")]
function c() {}
#[\Deprecated("m", reason: "x")]
function d() {}
#[\Deprecated("m", message: "again")]
function e() {}
#[\NoDiscard(["no"])]
function f(): int { return 1; }
#[\NoDiscard("m", "extra")]
function g(): int { return 1; }

foreach (['a', 'b', 'c', 'd', 'e', 'f', 'g'] as $fn) {
    try {
        $fn();
        echo "$fn: no throw\n";
    } catch (Throwable $t) {
        echo "$fn: ", get_class($t), ": ", $t->getMessage(), "\n";
    }
}

// what the ?string parameters accept is converted as before
#[\Deprecated(new Label, since: 8.5)]
function h() {}
#[\Deprecated(message: null, since: true)]
function i() {}
set_error_handler(function ($no, $str) { echo "notice: $str\n"; return true; });
h();
i();
--EXPECT--
a: TypeError: Deprecated::__construct(): Argument #1 ($message) must be of type ?string, array given
b: TypeError: Deprecated::__construct(): Argument #2 ($since) must be of type ?string, Random\IntervalBoundary given
c: ArgumentCountError: Deprecated::__construct() expects at most 2 arguments, 3 given
d: Error: Unknown named parameter $reason
e: Error: Named parameter $message overwrites previous argument
f: TypeError: NoDiscard::__construct(): Argument #1 ($message) must be of type ?string, array given
g: ArgumentCountError: NoDiscard::__construct() expects at most 1 argument, 2 given
notice: Function h() is deprecated since 8.5, use label()
notice: Function i() is deprecated since 1
