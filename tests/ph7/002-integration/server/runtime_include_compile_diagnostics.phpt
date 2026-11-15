--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a file included at run time says its compile errors in the response
--DESCRIPTION--
A unit compiled while the request runs -- an include or require -- shows its
compile diagnostics where they happen, in the response's own output (inside
an output buffer when one is open): a redeclaration's fatal, a parse error,
a compile warning the script then runs past. The server used to keep them
in the buffer meant for the requested script's own compile, and send nothing.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvincdiag_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/m.php", "<?php function f() {} echo \"before\\n\"; require 'redecl.php'; echo \"after\\n\";\n");
file_put_contents("$tmpdir/redecl.php", "<?php function f() {}\n");
file_put_contents("$tmpdir/mb.php", "<?php echo \"before\\n\"; require 'bad.php';\n");
file_put_contents("$tmpdir/bad.php", "<?php echo \"x\" \"y\";\n");
file_put_contents("$tmpdir/mob.php", "<?php ob_start(); echo \"in-ob\\n\"; require 'bad.php';\n");
file_put_contents("$tmpdir/mw.php", "<?php echo \"w\\n\"; include 'dep.php'; echo \"after\\n\";\n");
file_put_contents("$tmpdir/dep.php", "<?php final class E { final private function f() {} } echo \"dep-ran\\n\";\n");
$port = phpt_free_port(22350, 50);
$fp = popen('"' . $phl . '" -n -d display_errors=1 -d log_errors=0 -d html_errors=0 -S 127.0.0.1:' . $port
    . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 100; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
foreach (['/m.php', '/mb.php', '/mob.php', '/mw.php'] as $path) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET $path HTTP/1.1\r\nHost: localhost\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "$path:\n", str_replace($tmpdir, '%DIR%', trim(substr($out, strpos($out, "\r\n\r\n") + 4))), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (['m.php', 'redecl.php', 'mb.php', 'bad.php', 'mob.php', 'mw.php', 'dep.php'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir($tmpdir);
?>
--EXPECT--
/m.php:
before

Fatal error: Cannot redeclare function f() (previously declared in %DIR%/m.php:1) in %DIR%/redecl.php on line 1
Stack trace:
#0 {main}
/mb.php:
before

Parse error: syntax error, unexpected double-quoted string "y", expecting "," or ";" in %DIR%/bad.php on line 1
/mob.php:
in-ob

Parse error: syntax error, unexpected double-quoted string "y", expecting "," or ";" in %DIR%/bad.php on line 1
/mw.php:
w

Warning: Private methods cannot be final as they are never overridden by other classes in %DIR%/dep.php on line 1
dep-ran
after