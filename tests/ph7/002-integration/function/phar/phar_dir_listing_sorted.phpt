--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a directory of an archive lists its names in byte order
--DESCRIPTION--
php's phar directory stream sorts the names it lists with a binary string
compare, so readdir(), DirectoryIterator and FilesystemIterator all see
`10.txt` before `9.txt` and `B.txt` before `alpha.txt`, with bytes above 0x7f
last -- whatever order the entries were added in.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharsorted-' . getmypid();
@mkdir($d);
$p = new Phar("$d/a.phar");
foreach (['zeta.txt', 'Alpha.txt', 'beta/x.txt', 'B.txt', '10.txt', '9.txt', 'beta/a.txt', '_u.txt', 'alpha.txt',
          "\xc3\xa9.txt", "\x7f.txt", 'a', 'ab', 'a.b', 'A'] as $n) {
    $p[$n] = 'x';
}
unset($p);
$t = new PharData("$d/t.tar");
foreach (['zeta.txt', 'Alpha.txt', 'beta/x.txt', 'B.txt'] as $n) {
    $t[$n] = 'x';
}
unset($t);
$show = fn($s) => preg_replace_callback('/[^\x20-\x7e]/', fn($m) => sprintf('\x%02x', ord($m[0])), $s);
foreach (["a.phar", "a.phar/beta", "t.tar"] as $s) {
    $u = "phar://$d/$s";
    echo "$s\n";
    echo "  readdir:";
    $h = opendir($u);
    while (($e = readdir($h)) !== false) echo ' ', $show($e);
    closedir($h);
    echo "\n  DirectoryIterator:";
    foreach (new DirectoryIterator($u) as $f) echo ' ', $show($f->getFilename());
    echo "\n  FilesystemIterator:";
    foreach (new FilesystemIterator($u) as $f) echo ' ', $show($f->getFilename());
    echo "\n";
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
a.phar
  readdir: 10.txt 9.txt A Alpha.txt B.txt _u.txt a a.b ab alpha.txt beta zeta.txt \x7f.txt \xc3\xa9.txt
  DirectoryIterator: 10.txt 9.txt A Alpha.txt B.txt _u.txt a a.b ab alpha.txt beta zeta.txt \x7f.txt \xc3\xa9.txt
  FilesystemIterator: 10.txt 9.txt A Alpha.txt B.txt _u.txt a a.b ab alpha.txt beta zeta.txt \x7f.txt \xc3\xa9.txt
a.phar/beta
  readdir: a.txt x.txt
  DirectoryIterator: a.txt x.txt
  FilesystemIterator: a.txt x.txt
t.tar
  readdir: Alpha.txt B.txt beta zeta.txt
  DirectoryIterator: Alpha.txt B.txt beta zeta.txt
  FilesystemIterator: Alpha.txt B.txt beta zeta.txt
