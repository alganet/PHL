--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compile-time diagnostic of a unit compiled under @ is suppressed
--INI--
error_reporting=-1
--FILE--
<?php
// A unit compiled inside `@` -- an `@include`, an autoloader reached from
// `@class_exists()` -- compiles under the expression's suppression: its
// compile-time deprecation reaches the handler (with php's reduced
// error_reporting()) and error_get_last(), and is not printed.
$dir = sys_get_temp_dir() . '/phl_cds_' . getmypid();
@mkdir($dir);
file_put_contents("$dir/a.php", "<?php\nfunction cds_a(\$x = 1, \$y) { return \$y; }\necho \"a ran\\n\";\n");
file_put_contents("$dir/b.php", "<?php\nfunction cds_b(\$x = 1, \$y) { return \$y; }\necho \"b ran\\n\";\n");
file_put_contents("$dir/CdsAuto.php", "<?php\nfunction cds_c(\$x = 1, \$y) { return \$y; }\nclass CdsAuto {}\n");
@include "$dir/a.php";
echo error_get_last()['message'], "\n";
spl_autoload_register(function ($c) use ($dir) { require "$dir/$c.php"; });
var_dump(@class_exists('CdsAuto'));
set_error_handler(function ($no, $str) { echo "handler $no ", error_reporting(), ": ", $str, "\n"; return true; });
@include "$dir/b.php";
restore_error_handler();
foreach (['a.php', 'b.php', 'CdsAuto.php'] as $f) { unlink("$dir/$f"); }
rmdir($dir);
--EXPECT--
a ran
cds_a(): Optional parameter $x declared before required parameter $y is implicitly treated as a required parameter
bool(true)
handler 8192 4437: cds_b(): Optional parameter $x declared before required parameter $y is implicitly treated as a required parameter
b ran
