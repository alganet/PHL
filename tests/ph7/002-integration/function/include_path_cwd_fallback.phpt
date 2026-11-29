--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include_path open finds nothing along the path or beside the script, and then opens the name relative to the working directory, as php's include and fopen() do
--FILE--
<?php
$d = __DIR__ . '/include_path_cwd_fallback.d';
@mkdir("$d/work", 0777, true);
@mkdir("$d/lib", 0777, true);
file_put_contents("$d/work/here.txt", "in the working directory\n");
file_put_contents("$d/work/here.inc", "<?php echo 'included from the working directory', PHP_EOL;");
chdir("$d/work");
set_include_path("$d/lib");                 // the file is in none of these...
echo file_get_contents('here.txt', true);   // ...and not beside this script
$h = fopen('here.txt', 'r', true);
echo fgets($h);
fclose($h);
include 'here.inc';
var_dump(@file_get_contents('missing.txt', true));
unlink("$d/work/here.txt");
unlink("$d/work/here.inc");
chdir(__DIR__);   // Windows will not remove the working directory
rmdir("$d/work");
rmdir("$d/lib");
rmdir($d);
?>
--CLEAN--
<?php
$d = __DIR__ . '/include_path_cwd_fallback.d';
@unlink("$d/work/here.txt"); @unlink("$d/work/here.inc"); @rmdir("$d/work"); @rmdir("$d/lib"); @rmdir($d);
?>
--EXPECT--
in the working directory
in the working directory
included from the working directory
bool(false)
