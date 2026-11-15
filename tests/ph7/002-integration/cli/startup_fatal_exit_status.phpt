--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fatal error php's startup raises leaves the run's exit status at 255
--FILE--
<?php
// The error is said before the script, the script runs anyway, and the exit
// status is 255 unless the script exits with one of its own; a module that
// refuses to start runs nothing at all (254).
$dir = sys_get_temp_dir() . '/phl-startup-status-' . getmypid();
@mkdir($dir);
$null = PHP_OS_FAMILY === 'Windows' ? 'NUL' : '/dev/null';
$scripts = ['echo "ran\n";', 'echo "ran\n"; exit(3);', 'echo "ran\n"; exit(0);'];
foreach (['session.save_handler=user', 'mail.cr_lf_mode=bogus', 'browscap=' . $dir . '/none.ini', 'precision=10'] as $ini) {
    foreach ($scripts as $src) {
        file_put_contents("$dir/t.php", "<?php\n$src\n");
        $out = [];
        exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=0 -d ' . escapeshellarg($ini) . ' '
            . escapeshellarg("$dir/t.php") . " 2>$null", $out, $rc);
        echo explode('=', $ini)[0], ' | ', $src, ' => [', implode('|', $out), '] ', $rc, "\n";
    }
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
session.save_handler | echo "ran\n"; => [ran] 255
session.save_handler | echo "ran\n"; exit(3); => [ran] 3
session.save_handler | echo "ran\n"; exit(0); => [ran] 0
mail.cr_lf_mode | echo "ran\n"; => [ran] 255
mail.cr_lf_mode | echo "ran\n"; exit(3); => [ran] 3
mail.cr_lf_mode | echo "ran\n"; exit(0); => [ran] 0
browscap | echo "ran\n"; => [] 254
browscap | echo "ran\n"; exit(3); => [] 254
browscap | echo "ran\n"; exit(0); => [] 254
precision | echo "ran\n"; => [ran] 0
precision | echo "ran\n"; exit(3); => [ran] 3
precision | echo "ran\n"; exit(0); => [ran] 0
