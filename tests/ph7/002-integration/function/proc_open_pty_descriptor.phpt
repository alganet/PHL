--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
proc_open(): 'pty' entries share one pseudoterminal, the child on the slave side and $pipes on the master
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip POSIX-only behavior; not applicable on Windows"; }
elseif (!file_exists('/dev/ptmx')) { echo "skip no pseudoterminals here"; }
?>
--FILE--
<?php
/* Every 'pty' entry in one spec is the SAME terminal: what the child writes to
 * either descriptor arrives on the master side, through the terminal's own
 * output processing (a newline goes out as CR LF), and the child sees a tty
 * there. This engine did not know the kind and gave the child nothing. */
$ptyProc = proc_open('echo first >&3; echo second >&4; test -t 4 && echo tty >&3',
    [3 => ['pty'], 4 => ['pty']], $ptyPipes);
echo implode(' ', array_keys($ptyPipes)), ' ', stream_get_meta_data($ptyPipes[3])['mode'], "\n";
for ($ptyI = 0; $ptyI < 3; $ptyI++) {
    echo json_encode(fgets($ptyPipes[3])), "\n";
}
fclose($ptyPipes[3]);
fclose($ptyPipes[4]);
var_dump(proc_close($ptyProc));
?>
--EXPECT--
3 4 r+
"first\r\n"
"second\r\n"
"tty\r\n"
int(0)
