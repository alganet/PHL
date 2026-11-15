--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
error_log_mode is the mode php's logger creates its file with
--SKIPIF--
<?php
if (PHP_OS_FAMILY === 'Windows') {
    echo "skip POSIX file modes";
}
?>
--FILE--
<?php
// A quantity (0600 and 0o600 octal, 384 decimal) the logger uses when it is
// 1..0777, else 0644; the umask still applies, and an existing file keeps its
// mode. ini_set() changes it for the next file the logger creates.
$dir = sys_get_temp_dir() . '/phl-errlogmode-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/t.php", <<<'PHP'
<?php
umask(022);
if (isset($argv[1])) {
    ini_set('error_log_mode', $argv[1]);
}
trigger_error('x', E_USER_WARNING);
echo ini_get('error_log_mode');
PHP);
foreach (['', '0600', '0o600', '384', '0777', '0', '01000', '0x1ff', 'rt:0640'] as $mode) {
    $log = "$dir/e.log";
    @unlink($log);
    $args = ' -n -d log_errors=1 -d display_errors=0 -d error_log=' . escapeshellarg($log);
    $arg = '';
    if (strncmp($mode, 'rt:', 3) === 0) {
        $arg = ' ' . escapeshellarg(substr($mode, 3));
    } elseif ($mode !== '') {
        $args .= ' -d error_log_mode=' . escapeshellarg($mode);
    }
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . $args . ' ' . escapeshellarg("$dir/t.php") . $arg, $out);
    clearstatcache();
    printf("%-8s %s %o\n", $mode === '' ? '(none)' : $mode, implode('', $out), fileperms($log) & 0777);
}
chmod("$dir/e.log", 0600);
exec(escapeshellarg(PHP_BINARY) . ' -n -d log_errors=1 -d display_errors=0 -d error_log_mode=0644 -d error_log='
    . escapeshellarg("$dir/e.log") . ' ' . escapeshellarg("$dir/t.php"));
clearstatcache();
printf("existing %o\n", fileperms("$dir/e.log") & 0777);
unlink("$dir/e.log");
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
(none)   0644 644
0600     0600 600
0o600    0o600 600
384      384 600
0777     0777 755
0        0 644
01000    01000 644
0x1ff    0x1ff 755
rt:0640  0640 640
existing 600
