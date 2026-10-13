--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach key that is a list or a reference is a compile-time fatal on the foreach line
--FILE--
<?php
$cases = [
    "foreach ([] as\n[\$a]\n=> \$v) {}",
    "foreach ([] as\n&\$k\n=> \$v) {}",
];
$f = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'foreach_key_shape_' . getmypid() . '.php';
foreach ($cases as $code) {
    file_put_contents($f, "<?php\n" . $code . "\n");
    $out = (string) shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace($f, 'F', $out);
    foreach (explode("\n", trim($out)) as $line) {
        if ($line !== '' && strpos($line, 'Stack trace') === false && $line[0] !== '#') {
            echo trim($line), "\n";
        }
    }
    echo "==\n";
}
unlink($f);
?>
--EXPECT--
Fatal error: Cannot use list as key element in F on line 2
==
Fatal error: Key element cannot be a reference in F on line 2
==
