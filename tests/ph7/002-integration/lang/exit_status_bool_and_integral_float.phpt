--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An exit status given as a bool or an integral float coerces to its int, as php's `string|int $status` does
--FILE--
<?php
$cases = [
    'exit(true);', 'exit(false);', 'exit(2.0);', 'exit(7);',
    '$f = "exit"; $f(true);', '$f = "die"; $f(3.0);', 'exit(true) . 1;',
];
$dir = sys_get_temp_dir() . '/phl-exitst-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    echo $src, " => ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
exit(true); => 1
exit(false); => 0
exit(2.0); => 2
exit(7); => 7
$f = "exit"; $f(true); => 1
$f = "die"; $f(3.0); => 3
exit(true) . 1; => 1
