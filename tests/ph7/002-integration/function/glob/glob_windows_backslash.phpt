--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows glob() splits a pattern at a backslash too, and keeps the separator it found
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: elsewhere a backslash is an escape\n"); ?>
--FILE--
<?php
$d = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phl_wg_' . getmypid(); @mkdir($d); @mkdir("$d/sub"); @mkdir("$d/sub2");
file_put_contents("$d/a.php", ''); file_put_contents("$d/sub/b.php", ''); file_put_contents("$d/sub2/c.php", '');
$r = fn($a) => array_map(fn($p) => str_replace($d, 'D', $p), $a ?: []);
foreach (["$d\\", "$d\\*\\", "$d\\*\\*.php", "$d\\s*\\b.php", "$d\\sub\\", "$d/sub\\*", "$d\\*", "$d\\[a]*", "$d\\*/*.php"] as $p) {
    echo json_encode(str_replace($d, 'D', $p)), ' => ', json_encode($r(glob($p))), "\n";
}
unlink("$d/sub/b.php"); unlink("$d/sub2/c.php"); rmdir("$d/sub"); rmdir("$d/sub2"); unlink("$d/a.php"); rmdir($d);
--EXPECT--
"D\\" => ["D\\"]
"D\\*\\" => ["D\\sub2\\","D\\sub\\"]
"D\\*\\*.php" => ["D\\sub2\\c.php","D\\sub\\b.php"]
"D\\s*\\b.php" => ["D\\sub\\b.php"]
"D\\sub\\" => ["D\\sub\\"]
"D\/sub\\*" => ["D\/sub\\b.php"]
"D\\*" => ["D\\a.php","D\\sub","D\\sub2"]
"D\\[a]*" => ["D\\a.php"]
"D\\*\/*.php" => ["D\\sub\/b.php","D\\sub2\/c.php"]
