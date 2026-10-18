--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A shutdown function registered while the shutdown functions run is run after them
--FILE--
<?php
// A shutdown function may register more: php appends them and runs them after the
// ones already queued, arguments and all. Enough of them that the list has to grow
// while one of them is running.
function later(string $who, int $n, string ...$rest) {
    echo "$who $n ", implode(',', $rest), "\n";
    if ($n < 40) {
        register_shutdown_function('later', $who, $n + 1, str_repeat('x', $n % 3), "tail$n");
    }
}
register_shutdown_function(function () {
    echo "first\n";
    register_shutdown_function(function () { echo "registered by first\n"; });
});
register_shutdown_function('later', 'chain', 30, 'a', 'b');
register_shutdown_function(function () { echo "second\n"; });
echo "end of script\n";
--EXPECT--
end of script
first
chain 30 a,b
second
registered by first
chain 31 ,tail30
chain 32 x,tail31
chain 33 xx,tail32
chain 34 ,tail33
chain 35 x,tail34
chain 36 xx,tail35
chain 37 ,tail36
chain 38 x,tail37
chain 39 xx,tail38
chain 40 ,tail39
