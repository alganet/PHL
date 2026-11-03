--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Once an error handler throws for a builtin's diagnostic, that builtin calls the handler no more
--FILE--
<?php
/* php's exception stays pending while the internal function goes on, and php
 * calls no userland function then: the builtin's later diagnostics are
 * dropped, neither handled nor recorded. The next call reaches the handler
 * again. */
$seen = 0;
set_error_handler(function ($n, $s) use (&$seen) {
    $seen++;
    echo "handler: $s\n";
    throw new RuntimeException($s);
});
foreach (['fopen', 'file_get_contents'] as $f) {
    try {
        $f('php://filter/read=no.such.filter/resource=data:,x', ...($f == 'fopen' ? ['r'] : []));
        echo "not reached\n";
    } catch (RuntimeException $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
}
var_dump($seen, error_get_last());
--EXPECT--
handler: fopen(): Unable to locate filter "no.such.filter"
caught: fopen(): Unable to locate filter "no.such.filter"
handler: file_get_contents(): Unable to locate filter "no.such.filter"
caught: file_get_contents(): Unable to locate filter "no.such.filter"
int(2)
NULL
