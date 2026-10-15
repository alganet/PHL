--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A session_start() whose own warnings sent the headers fails on the cookie
--DESCRIPTION--
php sends the session cookie between opening the store and reading it. When
session_start()'s own option warnings have already sent the headers, that
send fails: php warns about the cookie, closes a user handler it opened, never
reads, creates no file, and leaves $_SESSION undefined.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-sess-cookie-' . getmypid();
@mkdir($dir);
$child = $dir . '/child.php';
file_put_contents($child, '<?php
class H implements SessionHandlerInterface {
    function open($p, $n): bool { echo "open\n"; return true; } function close(): bool { echo "close\n"; return true; }
    function read($i): string { echo "read\n"; return ""; } function write($i, $d): bool { echo "write\n"; return true; }
    function destroy($i): bool { return true; } function gc($m): int|false { return 0; }
}
if (getenv("PHLT_USER")) session_set_save_handler(new H);
var_dump(session_start(["bogus_option" => 1]));
var_dump(session_status(), isset($_SESSION), session_id());
');
foreach (['files' => '', 'user handler' => '1'] as $what => $user) {
    putenv('PHLT_USER=' . $user);
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d session.gc_probability=0'
        . ' -d session.save_path=' . escapeshellarg($dir) . ' ' . escapeshellarg($child) . ' 2>&1', $out);
    $text = str_replace([$child, strtr($child, '/', '\\')], 'CHILD', implode("\n", $out));
    echo "-- $what\n", trim($text), "\n";
}
var_dump(glob("$dir/sess_*"));
unlink($child);
rmdir($dir);
?>
--EXPECT--
-- files
Warning: session_start(): Setting option "bogus_option" failed in CHILD on line 8

Warning: session_start(): Session cookie cannot be sent after headers have already been sent (sent from CHILD on line 8) in CHILD on line 8
bool(false)
int(1)
bool(false)
string(0) ""
-- user handler
Warning: session_start(): Setting option "bogus_option" failed in CHILD on line 8
open

Warning: session_start(): Session cookie cannot be sent after headers have already been sent (sent from CHILD on line 8) in CHILD on line 8
close
bool(false)
int(1)
bool(false)
string(0) ""
array(0) {
}
