--TEST--
proc_get_status() reports a signal, its command and php's exit-only status cache
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--SKIPIF--
<?php if (!function_exists('proc_open') || DIRECTORY_SEPARATOR === '\\') die("skip needs POSIX proc_open\n"); ?>
--FILE--
<?php
function show($st) {
    unset($st['pid']);
    echo json_encode($st), "\n";
}
$p = proc_open('exec sleep 30', [], $pipes);
var_dump(proc_terminate($p, 9));
usleep(300000);
show(proc_get_status($p));   // signalled: not cached
show(proc_get_status($p));   // reaped by the last call: nothing to wait for
var_dump(proc_close($p));
$p = proc_open(['sh', '-c', 'exit 3'], [], $pipes);
usleep(300000);
show(proc_get_status($p));   // exited: cached
show(proc_get_status($p));
var_dump(proc_close($p));
$p = proc_open('exec sleep 30', [], $pipes);
var_dump(proc_terminate($p, 15));
var_dump(proc_close($p));     // the raw status of a signalled child
?>
--EXPECT--
bool(true)
{"command":"exec sleep 30","cached":false,"running":false,"signaled":true,"stopped":false,"exitcode":-1,"termsig":9,"stopsig":0}
{"command":"exec sleep 30","cached":false,"running":false,"signaled":false,"stopped":false,"exitcode":-1,"termsig":0,"stopsig":0}
int(-1)
{"command":"sh","cached":true,"running":false,"signaled":false,"stopped":false,"exitcode":3,"termsig":0,"stopsig":0}
{"command":"sh","cached":true,"running":false,"signaled":false,"stopped":false,"exitcode":3,"termsig":0,"stopsig":0}
int(3)
bool(true)
int(15)
