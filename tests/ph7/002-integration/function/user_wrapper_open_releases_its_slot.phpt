--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Opening and closing a user-wrapper stream does not grow memory
--FILE--
<?php
class PlainOpen {
    public $context;
    function stream_open($path, $mode, $options) { return true; }
}
class ByRefOpen {
    public $context;
    function stream_open($path, $mode, $options, &$opened) { return true; }
}
stream_wrapper_register('plain', 'PlainOpen');
stream_wrapper_register('byref', 'ByRefOpen');
function cycle(string $url): void {
    $stream = fopen($url, 'r');
    fclose($stream);
}
foreach (['plain://x', 'byref://x'] as $url) {
    // the same code warms up and is measured: a call site's first run, or a
    // variable's creation, is not what is measured
    $now = $before = $after = 0;
    for ($k = 0; $k < 3; $k++) {
        for ($i = 0; $i < ($k ? 500 : 50); $i++) {
            cycle($url);
        }
        $now = memory_get_usage();
        if ($k == 1) {
            $before = $now;
        } elseif ($k == 2) {
            $after = $now;
        }
    }
    var_dump($after === $before);
}
--EXPECT--
bool(true)
bool(true)
