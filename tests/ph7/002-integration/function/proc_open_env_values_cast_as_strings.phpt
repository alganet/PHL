--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
proc_open() casts environment values the user-visible way, and still starts the process
--SKIPIF--
<?php if (!is_executable('/usr/bin/env') || !is_executable('/usr/bin/true')) die('skip needs /usr/bin/env and /usr/bin/true'); ?>
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* An array value warns and exports "Array"; an empty value is not exported;
 * an object with no __toString() is php's Error, raised as proc_open()
 * returns. */
function run(array $env) {
    $pipes = null;
    try {
        $p = proc_open(['/usr/bin/env'], [1 => ['pipe', 'w']], $pipes, null, $env);
    } catch (Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
    $out = explode("\n", trim(stream_get_contents($pipes[1])));
    sort($out);
    echo implode("\n", $out), "\n--\n";
}
run(['LIST' => [1, 2], 'NUM' => 1.5, 'YES' => true, 'NO' => false, 'NONE' => null]);
try {
    proc_open(['/usr/bin/true'], [], $pipes, null, ['OBJ' => new stdClass, 'KEPT' => 'yes']);
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
run(['STR' => new class { function __toString() { return 'cast'; } }]);
--EXPECTF--

Warning: Array to string conversion in %s on line 8
LIST=Array
NUM=1.5
YES=1
--
Error: Object of class stdClass could not be converted to string
STR=cast
--
