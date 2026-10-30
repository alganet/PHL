--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Code running while include opens its file sees the include frame
--FILE--
<?php
class NoWrapper {
    public $context;
    function stream_open($path, $mode, $options, &$opened) {
        echo "stream_open sees: ", implode(' < ', array_column(debug_backtrace(DEBUG_BACKTRACE_IGNORE_ARGS), 'function')), "\n";
        return false;
    }
}
stream_wrapper_register('none', 'NoWrapper');
set_error_handler(function ($no, $msg) {
    $frames = array_slice(array_column(debug_backtrace(DEBUG_BACKTRACE_IGNORE_ARGS), 'function'), 1);
    echo "handler sees: ", implode(' < ', $frames), "\n";
    return true;
});
function load($what) { return include $what; }
function need($what) { require $what; }
load(__DIR__ . '/missing-file.inc');
load('none://anything');
try {
    need(__DIR__ . '/missing-file.inc');
} catch (Error $e) {
    echo "Error trace: ", implode(' < ', array_column($e->getTrace(), 'function')), "\n";
}
?>
--EXPECT--
handler sees: include < load
handler sees: include < load
stream_open sees: stream_open < include < load
handler sees: include < load
handler sees: include < load
handler sees: require < need
Error trace: need
