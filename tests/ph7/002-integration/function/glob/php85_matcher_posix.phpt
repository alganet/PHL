--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
glob() on POSIX: a backslash protects the next character, links are MARKed by what they point to, paths are not wrapper URLs
--DESCRIPTION--
In php 8.5's matcher a backslash protects the character after it unless
GLOB_NOESCAPE is given, so `br\[a\].txt` names the file br[a].txt. GLOB_MARK
marks a link to a directory as one, and GLOB_ONLYDIR follows it. A dangling
link exists for a literal name. glob() reads the raw path, so `file:/*` is the
directory called `file:`. Windows takes the backslash as a separator instead.
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die("skip POSIX: a backslash is a separator on Windows, and links differ"); ?>
--FILE--
<?php
$base = sys_get_temp_dir() . '/phl_globpx_' . getmypid();
@mkdir("$base/d1", 0777, true);
@mkdir("$base/file:");
foreach (['br[a].txt', 'q*.txt', 'plain.txt', 'd1/x.txt', 'file:/inside'] as $f) {
    touch("$base/$f");
}
symlink('d1', "$base/lnk");
symlink('nowhere', "$base/dangling");
$cwd = getcwd();
chdir($base);
foreach ([['br\\[a\\].txt', 0], ['br\\[a\\].txt', GLOB_NOESCAPE], ['q\\*.txt', 0], ['q*.txt', 0],
          ['l*', GLOB_MARK], ['*', GLOB_ONLYDIR], ['dangling', 0], ['dang*', 0],
          ['file:/*', 0], ['file://*', 0], ['plain.tx\\', 0]] as [$p, $f]) {
    echo str_pad($p, 16), str_pad((string)$f, 6), json_encode(glob($p, $f)), "\n";
}
chdir($cwd);
foreach (['br[a].txt', 'q*.txt', 'plain.txt', 'd1/x.txt', 'file:/inside', 'lnk', 'dangling'] as $f) {
    unlink("$base/$f");
}
rmdir("$base/d1");
rmdir("$base/file:");
rmdir($base);
?>
--EXPECT--
br\[a\].txt     0     ["br[a].txt"]
br\[a\].txt     4096  []
q\*.txt         0     ["q*.txt"]
q*.txt          0     ["q*.txt"]
l*              8     ["lnk\/"]
*               1073741824["d1","file:","lnk"]
dangling        0     ["dangling"]
dang*           0     ["dangling"]
file:/*         0     ["file:\/inside"]
file://*        0     ["file:\/\/inside"]
plain.tx\       0     []
