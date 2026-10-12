--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an entry's stat reports its own permission bits
--DESCRIPTION--
php's stat of an archive entry is the entry's permission bits: what
addFile() and buildFromDirectory() copied from the source file, 0666 less the
umask for content given as a string (offsetSet(), addFromString()), 0666 for a
file written through a url, what chmod() set, and an explicit directory's own
bits; a directory nothing declares is 0777. All of it is masked to read-only
(0555) unless the archive was opened for writing -- by a constructor while the
directive allowed it, or by a write-mode url -- so an archive only ever read
through a url, or a Phar constructed under phar.readonly, reports itself
read-only while a PharData does not.
--SKIPIF--
<?php
/* the permission bits pinned here are POSIX's */
if (PHP_OS_FAMILY === 'Windows') {
    die("skip POSIX permission bits\n");
}
?>
--INI--
phar.readonly=0
--FILE--
<?php
umask(022);
$d = sys_get_temp_dir() . '/phlt-pharperm-' . getmypid();
@mkdir($d);
@mkdir("$d/src");
file_put_contents("$d/src/f.txt", 'x');
chmod("$d/src/f.txt", 0750);
file_put_contents("$d/src/g.txt", 'y');
chmod("$d/src/g.txt", 0604);
$names = ['s.txt', 'o.txt', 'f.txt', 'g.txt', 'e', 'u.txt', 'beta', ''];
$show = function ($a) use ($d, $names) {
    $out = [];
    foreach ($names as $n) {
        $s = @stat("phar://$d/$a/$n");
        $out[] = ($n === '' ? '/' : $n) . '=' . ($s ? sprintf('%o', $s['mode']) : 'no');
    }
    return implode(' ', $out);
};
foreach (['phar' => 'Phar', 'tar' => 'PharData', 'zip' => 'PharData'] as $ext => $c) {
    $p = new $c("$d/a.$ext");
    $p->addFromString('s.txt', 'z');
    $p['o.txt'] = 'o';
    $p->addFile("$d/src/f.txt", 'f.txt');
    $p->buildFromDirectory("$d/src", '/g/');
    $p->addEmptyDir('e');
    if ($ext === 'phar') {
        file_put_contents("phar://$d/a.$ext/u.txt", 'u');
    }
    $p['s.txt']->chmod(0700);
    echo "$ext, constructed: ", $show("a.$ext"), "\n";
    echo "  getPerms: ", sprintf('%o', $p['o.txt']->getPerms()), "\n";
    unset($p);
}
foreach (glob("$d/src/*") as $f) unlink($f);
rmdir("$d/src");
?>
--EXPECT--
phar, constructed: s.txt=100700 o.txt=100644 f.txt=100750 g.txt=100604 e=40777 u.txt=100666 beta=no /=40777
  getPerms: 100644
tar, constructed: s.txt=100700 o.txt=100644 f.txt=100750 g.txt=100604 e=40777 u.txt=no beta=no /=40777
  getPerms: 100644
zip, constructed: s.txt=100700 o.txt=100644 f.txt=100750 g.txt=100604 e=40777 u.txt=no beta=no /=40777
  getPerms: 100644
