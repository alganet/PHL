--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
exit() returns with the exception an output handler threw on its message
--FILE--
<?php
ob_start(function ($text) {
    fwrite(STDOUT, "Handler: " . $text);
    throw new Exception('test');
}, chunk_size: 10);
try {
    exit("Hello world!\n");
} catch (Throwable $e) {
    echo $e::class, ': ', $e->getMessage(), PHP_EOL;
}
echo "After?\n";
function f() { exit("again and again\n"); }
try { f(); } catch (Exception $e) { echo "caught in f: ", $e->getMessage(), "\n"; }
ob_end_clean();
echo "unbuffered\n";
exit("bye\n");
echo "never\n";
--EXPECT--
Handler: Hello world!
Hello world!
Exception: test
After?
again and again
