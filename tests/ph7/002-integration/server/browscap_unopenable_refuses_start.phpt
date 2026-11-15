--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a browscap file it cannot open refuses to start the server
--DESCRIPTION--
php starts its modules once, before the server listens: a browscap file it
cannot open makes the standard module refuse to start, and the server exits
with 254 having said why on its own output (in HTML, the server's default),
never serving a request.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(22000, 50);
$cmd = 'exec "' . $phl . '" -n -d display_errors=1 -d log_errors=0 -d browscap=/nonexistent/phl_browscap.ini -S 127.0.0.1:' . $port . ' -t "' . sys_get_temp_dir() . '"';
$p = proc_open($cmd, [1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
stream_set_blocking($pipes[1], false);
$out = '';
$code = null;
for ($t = 0; $t < 50; $t++) {
    $out .= stream_get_contents($pipes[1]);
    $st = proc_get_status($p);
    if (!$st['running']) { $code = $st['exitcode']; break; }
    usleep(100000);
}
if ($code === null) {
    proc_terminate($p);
    echo "still running\n";
}
$out .= stream_get_contents($pipes[1]);
fclose($pipes[1]);
fclose($pipes[2]);
proc_close($p);
echo $out, "\nexit: ", var_export($code, true), "\n";
?>
--EXPECT--
<br />
<b>Warning</b>:  Cannot open "/nonexistent/phl_browscap.ini" for reading in <b>Unknown</b> on line <b>0</b><br />
<br />
<b>Fatal error</b>:  Unable to start standard module in <b>Unknown</b> on line <b>0</b><br />
Stack trace:
#0 {main}

exit: 254