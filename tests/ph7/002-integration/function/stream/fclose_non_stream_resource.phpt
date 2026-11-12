--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fclose() of a resource that is no stream is php's TypeError
--DESCRIPTION--
A stream context, a stream filter or a stream factory handed to fclose() (or
gzclose(), the same body under its own name) is "must be an open stream
resource", the TypeError every other stream function already raises for it
and fclose() raises for a closed stream. Here fclose() warned "Expecting an
IO handle" and answered false.
--FILE--
<?php
class W { public $context; function stream_open($p, $m, $o, &$x) { return true; } }
stream_wrapper_register("aa", "W");
$t = fopen('php://memory', 'r+');
$kinds = [
    'context' => stream_context_create(),
    'filter' => stream_filter_append($t, 'string.rot13'),
    'stream factory' => array_values(get_resources('stream factory'))[0],
];
foreach ($kinds as $k => $r) {
    foreach (['fclose', 'gzclose'] as $fn) {
        try {
            var_dump($fn($r));
        } catch (TypeError $e) {
            echo "$k, $fn(): ", $e->getMessage(), "\n";
        }
    }
}
var_dump(fclose($t));
--EXPECT--
context, fclose(): fclose(): Argument #1 ($stream) must be an open stream resource
context, gzclose(): gzclose(): Argument #1 ($stream) must be an open stream resource
filter, fclose(): fclose(): Argument #1 ($stream) must be an open stream resource
filter, gzclose(): gzclose(): Argument #1 ($stream) must be an open stream resource
stream factory, fclose(): fclose(): Argument #1 ($stream) must be an open stream resource
stream factory, gzclose(): gzclose(): Argument #1 ($stream) must be an open stream resource
bool(true)
