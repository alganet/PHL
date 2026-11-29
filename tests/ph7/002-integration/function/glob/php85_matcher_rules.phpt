--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
glob() follows php 8.5's own matcher: `!` negates a bracket and `^` does not, POSIX classes, braces left to right
--DESCRIPTION--
php 8.5 stopped asking the C library for glob(3); its main/php_glob.c, the
OpenBSD glob, decides what matches on every platform. In it, a bracket negates
with `!` and, since php 8.5.13, a leading `^` too, `[[:upper:]]` and its
siblings are known, and an unknown class matches nothing. Braces expand left
to right with each alternative sorted on its own, a leading dot must be matched
literally, and none of it opens a stream, so no resource number is used. PHL's
glob() was PHP code over opendir(): it took `^` as a negation, used up a
resource number, and its strglob() knew no escapes.
--FILE--
<?php
$base = sys_get_temp_dir() . '/phl_glob85_' . getmypid();
@mkdir("$base/d1", 0777, true);
@mkdir("$base/d2");
foreach (['a.txt', 'b.php', 'B.txt', '.dot', 'c10', 'c2', 'Z9', 'd1/x.txt', 'd2/y.php'] as $f) {
    touch("$base/$f");
}
$cwd = getcwd();
chdir($base);
$show = fn($r) => json_encode(is_array($r) ? str_replace(DIRECTORY_SEPARATOR, '/', $r) : $r);
foreach ([['[^a]*.txt', 0], ['[!a]*.txt', 0], ['[[:upper:]]*', 0], ['[[:digit:]]*', 0], ['c[0-9]*', 0],
          ['[[:foo:]]*', 0], ['[[:foo:]]*', GLOB_NOCHECK], ['{b,a}*', GLOB_BRACE], ['{d{1,2},c}*', GLOB_BRACE],
          ['{a,b', GLOB_BRACE], ['*', GLOB_ONLYDIR], ['d*', GLOB_MARK], ['.*', 0], ['*/*', 0], ['nomatch', 0],
          ['nomatch', GLOB_NOCHECK], ['*', 0]] as [$p, $f]) {
    echo str_pad($p, 14), str_pad((string)$f, 6), $show(glob($p, $f)), "\n";
}
set_error_handler(function ($no, $msg) { echo "W: $msg\n"; return true; });
var_dump(glob('*', 123456));
restore_error_handler();
$a = (int)fopen('php://memory', 'r');
glob('*');
glob('*/*');
echo 'numbers used: ', (int)fopen('php://memory', 'r') - $a - 1, "\n";
chdir($cwd);
foreach (['a.txt', 'b.php', 'B.txt', '.dot', 'c10', 'c2', 'Z9', 'd1/x.txt', 'd2/y.php'] as $f) {
    unlink("$base/$f");
}
rmdir("$base/d1");
rmdir("$base/d2");
rmdir($base);
?>
--EXPECT--
[^a]*.txt     0     ["B.txt"]
[!a]*.txt     0     ["B.txt"]
[[:upper:]]*  0     ["B.txt","Z9"]
[[:digit:]]*  0     []
c[0-9]*       0     ["c10","c2"]
[[:foo:]]*    0     []
[[:foo:]]*    16    ["[[:foo:]]*"]
{b,a}*        128   ["b.php","a.txt"]
{d{1,2},c}*   128   ["d1","d2","c10","c2"]
{a,b          128   []
*             1073741824["d1","d2"]
d*            8     ["d1\/","d2\/"]
.*            0     [".","..",".dot"]
*/*           0     ["d1\/x.txt","d2\/y.php"]
nomatch       0     []
nomatch       16    ["nomatch"]
*             0     ["B.txt","Z9","a.txt","b.php","c10","c2","d1","d2"]
W: glob(): At least one of the passed flags is invalid or not supported on this platform
bool(false)
numbers used: 0
