--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
header_register_callback() runs at the end of a run that printed nothing
--FILE--
<?php
// With no output at all the callback runs as the run ends, after the shutdown
// functions (STDERR is not the response, so writing there sends nothing); an
// uncallable callback is refused at registration.
try {
    header_register_callback('phl_no_such_function');
} catch (TypeError $e) {
    fwrite(STDERR, $e->getMessage() . "\n");
}
fwrite(STDERR, var_export(header_register_callback(function () {
    echo "callback, sent=", var_export(headers_sent(), true), "\n";
}), true) . "\n");
register_shutdown_function(function () { fwrite(STDERR, "shutdown function\n"); });
--EXPECT--
header_register_callback(): Argument #1 ($callback) must be a valid callback, function "phl_no_such_function" not found or invalid function name
true
shutdown function
callback, sent=true
