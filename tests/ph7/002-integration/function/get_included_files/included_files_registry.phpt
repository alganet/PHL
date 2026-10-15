--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_included_files() lists every file included so far, the main script first
--DESCRIPTION--
php's registry of included files starts with the main script and keeps every
file that was included, by its full path, in order, each once. A file that
failed to open is not in it. include_once of the main script is a no-op, since
the main script is in the registry too.
--FILE--
<?php
$dir = realpath(sys_get_temp_dir()) . '/phl-incfiles-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/a.php", "<?php \$fromA = 1;");
file_put_contents("$dir/b.php", "<?php return [count(get_included_files()), basename(get_included_files()[2])];");
$show = function () use ($dir) {
    return implode(",", array_map(fn($f) => str_contains($f, "phl-incfiles-") ? basename($f) : ($f === __FILE__ ? 'MAIN' : $f), get_included_files()));
};
echo $show(), "\n";
@include "$dir/missing.php";
include "$dir/a.php";
include "$dir/a.php";
include_once "$dir/a.php";
echo $show(), "\n";
echo implode(",", include "$dir/b.php"), "\n";
var_dump(include_once __FILE__);
var_dump(get_required_files() === get_included_files());
unlink("$dir/a.php");
unlink("$dir/b.php");
rmdir($dir);
--EXPECT--
MAIN
MAIN,a.php
3,b.php
bool(true)
bool(true)
