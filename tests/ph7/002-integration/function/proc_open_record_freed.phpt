--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A proc_open() process record and its pipe ends go with their last values, so starting processes does not grow memory; the handle's last value closes its pipes as php's destructor does, and a copy outliving proc_close() reads as a closed resource
--SKIPIF--
<?php
if (PHP_OS_FAMILY === 'Windows') { echo 'skip proc_open() pipes are a POSIX shape here'; }
?>
--FILE--
<?php
function flat($fn, $n = 300) {
    for ($i = 0; $i < 30; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < $n; $i++) { $fn(); }
    return (memory_get_usage() - $m) / $n > 64 ? 'grows' : 'flat';
}
echo 'proc_close: ', flat(function () { $p = proc_open(['true'], [1 => ['pipe', 'w']], $pipes); fclose($pipes[1]); proc_close($p); }), "\n";
echo 'proc_close, pipes still named: ', flat(function () { $p = proc_open(['true'], [0 => ['pipe', 'r'], 1 => ['pipe', 'w']], $pipes); proc_close($p); }), "\n";
echo 'never closed: ', flat(function () { $p = proc_open(['true'], [1 => ['pipe', 'w']], $pipes); stream_get_contents($pipes[1]); }), "\n";
/* the process handle's last value is php's destructor: its pipes are closed */
$p = proc_open(['true'], [0 => ['pipe', 'r'], 1 => ['pipe', 'w']], $pipes);
$copy = $p;
unset($p);
var_dump(is_resource($pipes[0]), is_resource($copy));
unset($copy);
var_dump(is_resource($pipes[0]), is_resource($pipes[1]));
/* and after proc_close() a copy still reads as a closed resource */
$p = proc_open(['true'], [1 => ['pipe', 'w']], $pipes);
$q = $p;
var_dump(proc_close($p), is_resource($q), gettype($q));
--EXPECT--
proc_close: flat
proc_close, pipes still named: flat
never closed: flat
bool(true)
bool(true)
bool(false)
bool(false)
int(0)
bool(false)
string(17) "resource (closed)"
