--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session.auto_start reports its failures as php's request startup does
--DESCRIPTION--
The auto-started session opens before any script, so what it reports is
`PHP Request Startup: ...` in `Unknown on line 0`, not a session_start() call.
A save handler or serializer name with nothing behind it leaves the session
module disabled from the start: status 0, no module name, and auto_start
says nothing; an explicit session_start() warns.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-sess-autostart-' . getmypid();
@mkdir($dir);
$missing = $dir . '/missing';
$child = $dir . '/child.php';
file_put_contents($child, '<?php
$started = getenv("PHLT_START") ? session_start() : null;
echo "status: ", session_status(), "\n";
echo "module: ", var_export(session_module_name(), true), "\n";
$e = error_get_last();
echo "last: ", $e ? $e["message"] : "none", "\n";
echo "started: ", var_export($started, true), "\n";
');
$cases = [
    ['a store that cannot open', "-d session.auto_start=1 -d session.save_path=$missing", ''],
    ['an unknown save handler', '-d session.auto_start=1 -d session.save_handler=bogus', ''],
    ['an unknown serializer', '-d session.auto_start=1 -d session.serialize_handler=bogus', ''],
    ['session_start() with an unknown save handler', '-d session.save_handler=bogus', '1'],
];
foreach ($cases as [$what, $ini, $start]) {
    putenv('PHLT_START=' . $start);
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d session.gc_probability=0 '
        . $ini . ' ' . escapeshellarg($child) . ' 2>&1', $out);
    $text = implode("\n", $out);
    $text = preg_replace('/open\([^)]*\) failed: [^\n]*? in /', 'open(...) failed: ... in ', $text);
    $text = str_replace([$missing, strtr($missing, '/', '\\'), $child, strtr($child, '/', '\\')],
        ['MISSING', 'MISSING', 'CHILD', 'CHILD'], $text);
    echo "-- $what\n", trim($text), "\n";
}
unlink($child);
rmdir($dir);
?>
--EXPECT--
-- a store that cannot open
Warning: PHP Request Startup: open(...) failed: ... in Unknown on line 0

Warning: PHP Request Startup: Failed to read session data: files (path: MISSING) in Unknown on line 0
status: 1
module: 'files'
last: PHP Request Startup: Failed to read session data: files (path: MISSING)
started: NULL
-- an unknown save handler
status: 0
module: ''
last: none
started: NULL
-- an unknown serializer
status: 0
module: 'files'
last: none
started: NULL
-- session_start() with an unknown save handler
Warning: session_start(): Cannot find session save handler "bogus" - session startup failed in CHILD on line 2
status: 0
module: ''
last: session_start(): Cannot find session save handler "bogus" - session startup failed
started: false
