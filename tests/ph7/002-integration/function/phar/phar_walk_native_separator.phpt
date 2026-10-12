--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a recursive walk descends, and the paths it builds open
--DESCRIPTION--
A RecursiveDirectoryIterator over a phar url joins each child with the
platform's separator -- `\` on Windows -- and php unixifies a phar url there
before it splits it, entry part included. So every door takes the walk's own
pathnames: isDir() and is_dir() see the archive's directories, the walk
descends into them, and the files open, are stat()ed and list.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharsep-' . getmypid();
@mkdir($d);
$p = new Phar("$d/a.phar");
$p['beta/x.txt'] = 'x';
$p['beta/g/h.txt'] = 'hh';
$p['y.txt'] = 'yyy';
unset($p);
$u = "phar://$d/a.phar";
$rel = fn($s) => strtr(substr($s, strlen($u)), '\\', '/');
$it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($u, FilesystemIterator::SKIP_DOTS),
    RecursiveIteratorIterator::SELF_FIRST);
foreach ($it as $k => $f) {
    echo $rel($k), ': ', $f->isDir() ? 'dir' : 'file', ' is_dir=', var_export(is_dir($k), true);
    if ($f->isFile()) {
        echo ' size=', filesize($k), ' read=', file_get_contents($k);
    } else {
        echo ' lists=', implode(',', scandir($k));
    }
    echo "\n";
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
/beta: dir is_dir=true lists=g,x.txt
/beta/g: dir is_dir=true lists=h.txt
/beta/g/h.txt: file is_dir=false size=2 read=hh
/beta/x.txt: file is_dir=false size=1 read=x
/y.txt: file is_dir=false size=3 read=yyy
