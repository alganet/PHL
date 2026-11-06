--TEST--
A plain-file open takes .. over a path component that does not exist, as php expands the path first
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--SKIPIF--
<?php if (DIRECTORY_SEPARATOR === '\\') die("skip POSIX paths and symlinks\n"); ?>
--FILE--
<?php
$base = sys_get_temp_dir() . '/phl_dotdot_' . getmypid();
mkdir("$base/real/deep", 0777, true);
file_put_contents("$base/real/deep/g.txt", "G");
file_put_contents("$base/real/f.txt", "F");
file_put_contents("$base/real/i.php", "<?php return 'included';");
symlink("$base/real/deep", "$base/lnk");
chdir($base);
// An open takes `..` over a component that does not exist...
foreach (["nope/../real/f.txt", "real/nope/../deep/nope2/../g.txt", "lnk/../f.txt", "real//deep/./../f.txt",
          "real/f.txt/../f.txt", "real/f.txt/x/../../f.txt"] as $p) {
    $h = @fopen($p, "r");
    echo $p, " => ", $h ? fread($h, 10) : "false", "\n";
}
var_dump(file_get_contents("nope/../real/f.txt"));
var_dump(file_put_contents("nope/../real/w.txt", "W"), file_get_contents("real/w.txt"));
var_dump(copy("nope/../real/f.txt", "nope/../real/c.txt"), file_get_contents("real/c.txt"));
var_dump(include "nope/../real/i.php");
// ...and nothing else does
var_dump(file_exists("nope/../real/f.txt"), is_file("nope/../real/f.txt"), realpath("nope/../real/f.txt"));
var_dump(@filesize("nope/../real/f.txt"), @opendir("nope/../real"), @unlink("nope/../real/w.txt"), @mkdir("nope/../real/d"));
foreach (["real/deep/g.txt", "real/f.txt", "real/i.php", "real/w.txt", "real/c.txt"] as $f) unlink("$base/$f");
unlink("$base/lnk"); rmdir("$base/real/deep"); rmdir("$base/real"); chdir(sys_get_temp_dir()); rmdir($base);
?>
--EXPECT--
nope/../real/f.txt => F
real/nope/../deep/nope2/../g.txt => G
lnk/../f.txt => F
real//deep/./../f.txt => F
real/f.txt/../f.txt => false
real/f.txt/x/../../f.txt => false
string(1) "F"
int(1)
string(1) "W"
bool(true)
string(1) "F"
string(8) "included"
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
