--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A browscap syntax error is said at startup, and the sections before it stay
--DESCRIPTION--
php parses the browscap file once, as the standard module starts, and its
loader ignores the parser's verdict: a syntax error is written to standard
error at startup in the ini parser's unbuffered form ("PHP:  syntax error,
..."), and every section parsed before it -- a half-read one included -- is
the table get_browser() answers from for the whole run, whatever happens to
the file later. Here the file was parsed at each call: the error was a
Warning there, and get_browser() answered false.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-browscap-syntax-' . getmypid();
@mkdir($dir);
$dir = realpath($dir);
$ini = "$dir/browscap.ini";
file_put_contents($ini, "[*]\nbrowser=Default\n\n[Mozilla/5.0*]\nParent=*\nbrowser=Moz\nplatform=Linux\n= oops\nversion=2\n[Opera*]\nbrowser=Op\n");
file_put_contents("$dir/s.php", <<<'PHP'
<?php
echo "the script ran\n";
$f = ini_get('browscap');
file_put_contents($f, "[[[ rewritten\n");
$b = get_browser("Mozilla/5.0 (X11)", true);
echo $b['browser'], ' ', $b['platform'] ?? '-', ' ', $b['version'] ?? '-', "\n";
var_dump(get_browser("Opera/9", true)['browser']);
PHP);
exec(escapeshellarg(PHP_BINARY) . ' -n -d ' . escapeshellarg("browscap=$ini") . ' ' . escapeshellarg("$dir/s.php")
    . ' 2>' . escapeshellarg("$dir/err.txt"), $out, $rc);
echo implode("\n", $out), "\nexit $rc\n";
echo "-- standard error\n", str_replace(strtr($dir, '\\', '/'), '<dir>', strtr(str_replace("\r\n", "\n", file_get_contents("$dir/err.txt")), '\\', '/'));
foreach (['browscap.ini', 's.php', 'err.txt'] as $f) {
    unlink("$dir/$f");
}
rmdir($dir);
?>
--EXPECT--
the script ran
Moz Linux -
string(7) "Default"
exit 0
-- standard error
PHP:  syntax error, unexpected '=' in <dir>/browscap.ini on line 8