--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session.save_path "N;MODE;DIR": the files store nests N levels deep by the id's first characters, creates with MODE, refuses a bad mode and a too-short id, and does not collect
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$d = __DIR__ . '/session_save_path_depth_mode.d';
@mkdir("$d/a/b", 0777, true);
foreach (["1;-1;$d", "1;010000;$d", "40;$d", "2;0640;$d", "1;$d", "0;$d"] as $p) {
    echo "== ", str_replace($d, 'D', $p), "\n";
    session_save_path($p);
    session_id('abcdef0123');
    var_dump(session_start());
    if (session_status() == PHP_SESSION_ACTIVE) { $_SESSION['x'] = 1; session_write_close(); }
}
$want = ["$d/a/b/sess_abcdef0123" => 0640, "$d/a/sess_abcdef0123" => 0600, "$d/sess_abcdef0123" => 0600];
foreach ($want as $f => $mode) {
    $ok = file_exists($f) && (PHP_OS_FAMILY === 'Windows' || (fileperms($f) & 0777) === $mode);
    echo str_replace($d, 'D', $f), ': ', $ok ? 'there, mode as asked' : 'missing or wrong mode', "\n";
    @unlink($f);
}
session_save_path("2;$d");
session_id('abcdef0123');
session_start();
var_dump(session_gc());
session_write_close();
@unlink("$d/a/b/sess_abcdef0123");
rmdir("$d/a/b"); rmdir("$d/a"); rmdir($d);
ob_end_flush();
?>
--EXPECTF--
== 1;-1;D

Warning: The second parameter in session.save_path is invalid in %s on line %d

Warning: session_start(): Failed to initialize storage module: files (path: 1;-1;%s) in %s on line %d
bool(false)
== 1;010000;D

Warning: The second parameter in session.save_path is invalid in %s on line %d

Warning: session_start(): Failed to initialize storage module: files (path: 1;010000;%s) in %s on line %d
bool(false)
== 40;D

Warning: session_start(): Failed to create session data file path. Too short session ID, invalid save_path or path length exceeds %d characters in %s on line %d

Warning: session_start(): Failed to read session data: files (path: 40;%s) in %s on line %d
bool(false)
== 2;0640;D
bool(true)
== 1;D
bool(true)
== 0;D
bool(true)
D/a/b/sess_abcdef0123: there, mode as asked
D/a/sess_abcdef0123: there, mode as asked
D/sess_abcdef0123: there, mode as asked
bool(false)
