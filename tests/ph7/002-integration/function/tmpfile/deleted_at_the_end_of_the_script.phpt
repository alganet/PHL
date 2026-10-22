--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A tmpfile() the script never closes is deleted when the script ends
--DESCRIPTION--
php closes every resource the request still holds once its shutdown functions,
destructors and output buffers are done, and a tmpfile() stream deletes its
file as it closes. A child run reports its tmpfile() names; once it has
exited, neither file is there.
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') echo "skip popen"; ?>
--FILE--
<?php
$exe = getenv('PHPT_TARGET_EXECUTABLE') ?: PHP_BINARY;
$script = sys_get_temp_dir() . '/phl_tmpfile_end_' . getmypid() . '.php';
file_put_contents($script, '<?php $a = tmpfile(); $b = tmpfile(); fwrite($a, "x");'
    . ' echo stream_get_meta_data($a)["uri"], "\n", stream_get_meta_data($b)["uri"], "\n";'
    . ' echo var_export(file_exists(stream_get_meta_data($a)["uri"]), true), "\n";');
$p = popen(escapeshellarg($exe) . ' ' . escapeshellarg($script), 'r');
$out = stream_get_contents($p);
pclose($p);
unlink($script);
[$a, $b, $seen] = explode("\n", $out);
echo "while running: $seen\n";
echo "after: ", var_export(file_exists($a), true), " ", var_export(file_exists($b), true), "\n";
?>
--EXPECT--
while running: true
after: false false
