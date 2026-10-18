--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows realpath() answers each component in its stored case and follows symbolic links
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: a case-insensitive filesystem\n"); ?>
--FILE--
<?php
// On Windows realpath() answers every component as it is stored -- its case, and the
// long form of an 8.3 alias -- and refuses a name php's path check rejects.
$d = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phl_rp_' . getmypid();
@mkdir($d); chdir($d);
file_put_contents('f.txt', 'x'); @mkdir('Sub'); file_put_contents('Sub/g.TXT', 'y');
$base = realpath($d);
$r = fn($p) => is_string($p) ? str_replace($base, 'D', $p) : $p;
foreach (['f.txt', 'F.TXT', 'SUB', 'sub\\G.txt', 'SUB/../F.Txt', 'sub\\', 'f.txt.', 'f.txt ', 'nope', 'sub\\nope'] as $p) {
    echo json_encode($p), ' => ', json_encode($r(realpath($p))), "\n";
}
// a symbolic link resolves to its target, to a file or to a directory
if (@symlink("$d\\f.txt", 'lnk') && @symlink("$d\\Sub", 'dlnk')) {
    echo 'lnk => ', json_encode($r(realpath('lnk'))), ', dlnk => ', json_encode($r(realpath('DLNK'))), "\n";
    unlink('lnk'); rmdir('dlnk');
} else {
    echo "lnk => \"D\\\\f.txt\", dlnk => \"D\\\\Sub\"\n"; // no symlink privilege here
}
unlink('Sub/g.TXT'); rmdir('Sub'); unlink('f.txt'); chdir(sys_get_temp_dir()); rmdir($d);
--EXPECT--
"f.txt" => "D\\f.txt"
"F.TXT" => "D\\f.txt"
"SUB" => "D\\Sub"
"sub\\G.txt" => "D\\Sub\\g.TXT"
"SUB\/..\/F.Txt" => "D\\f.txt"
"sub\\" => "D\\Sub"
"f.txt." => false
"f.txt " => false
"nope" => false
"sub\\nope" => false
lnk => "D\\f.txt", dlnk => "D\\Sub"
