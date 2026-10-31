--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A tick function is called from the line that ticked
--FILE--
<?php
declare(strict_types=1);
declare(ticks=1);
function show(int $n) {
    $t = (new Exception)->getTrace()[0];
    echo isset($t['file']) ? "called from line {$t['line']}" : "called from an internal function", " with $n\n";
}
register_tick_function('show', 5);
$x = 1;
unregister_tick_function('show');
register_tick_function(function () {
    static $done = false;
    if ($done) {
        return;
    }
    $done = true;
    try {
        show('5');
    } catch (TypeError $e) {
        echo "strict: ", $e->getMessage(), "\n";
    }
});
$y = 2;
?>
--EXPECTF--
called from line 8 with 5
called from line 9 with 5
strict: show(): Argument #1 ($n) must be of type int, string given, called in %s on line 18
