--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive's walk lists its directory when the archive is constructed
--DESCRIPTION--
Phar and PharData walk the directory stream their constructor opened, and
that stream copied the directory's names when it was opened. An entry added
afterwards is never walked, however many times the walk is rewound; one
removed afterwards still is, and its file info is the constructor's refusal.
getChildren() constructs its child, so a descent lists the subdirectory as it
is at that moment. count() is the archive's, not the walk's.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-pharls-' . getmypid() . '.tar';
@unlink($f);
function rel($s) {
    global $f;
    $real = realpath(dirname($f)) . '/' . basename($f);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($f, '\\', '/'), $f], 'T', $s);
}
function walk($tag, $it) {
    $it->rewind();
    while ($it->valid()) {
        echo $tag, ': ', rel($it->key()), ' ';
        try {
            $v = $it->current();
            echo is_object($v) ? get_class($v) . ' ' . ($v->isDir() ? 'dir' : $v->getSize()) : rel($v);
        } catch (Throwable $e) {
            echo get_class($e), ': ', rel($e->getMessage());
        }
        echo ' [', $it->getFilename(), ' ', $it->isFile() ? 'file' : '-', "]\n";
        $it->next();
    }
}
$p = new PharData($f);
$p['a.txt'] = 'A';
$p['d/b.txt'] = 'BB';
walk('new', $p);
echo "==\n";
$q = new PharData($f);
$q['c.txt'] = 'C';
$q['d/e.txt'] = 'E';
$q['m.txt'] = 'MMM';
walk('added', $q);
walk('rewound', $q);
var_dump(count($q));
echo "==\n";
$r = new PharData($f);
unset($r['a.txt'], $r['d/b.txt']);
walk('removed', $r);
echo "==\n";
$s = new PharData($f);
foreach ($s as $k => $v) {
    if ($v->isDir()) {
        $s['d/f.txt'] = 'F';
        $c = $s->getChildren();
        $s['d/g.txt'] = 'G';
        walk('child', $c);
    }
}
$u = new PharData("phar://$f/d");
$s['d/h.txt'] = 'H';
walk('url', $u);
echo "==\n";
$m = new PharData($f, FilesystemIterator::KEY_AS_FILENAME | FilesystemIterator::CURRENT_AS_PATHNAME
    | FilesystemIterator::UNIX_PATHS);
unset($m['c.txt']);
walk('modes', $m);
foreach (new RecursiveIteratorIterator(new PharData($f, FilesystemIterator::CURRENT_AS_PATHNAME | FilesystemIterator::UNIX_PATHS)) as $v) {
    echo 'tree: ', rel($v), "\n";
}
unset($p, $q, $r, $s, $c, $u, $m);
Phar::unlinkArchive($f);
?>
--EXPECT--
==
added: phar://T/a.txt PharFileInfo 1 [a.txt file]
added: phar://T/d PharFileInfo dir [d -]
rewound: phar://T/a.txt PharFileInfo 1 [a.txt file]
rewound: phar://T/d PharFileInfo dir [d -]
int(5)
==
removed: phar://T/a.txt RuntimeException: Cannot access phar file entry '/a.txt' in archive 'T' [a.txt -]
removed: phar://T/c.txt PharFileInfo 1 [c.txt file]
removed: phar://T/d PharFileInfo dir [d -]
removed: phar://T/m.txt PharFileInfo 3 [m.txt file]
==
child: phar://T/d/e.txt PharFileInfo 1 [e.txt file]
child: phar://T/d/f.txt PharFileInfo 1 [f.txt file]
url: phar://T/d/e.txt PharFileInfo 1 [e.txt file]
url: phar://T/d/f.txt PharFileInfo 1 [f.txt file]
url: phar://T/d/g.txt PharFileInfo 1 [g.txt file]
==
modes: c.txt phar://T/c.txt [c.txt -]
modes: d phar://T/d [d -]
modes: m.txt phar://T/m.txt [m.txt file]
tree: phar://T/d/e.txt
tree: phar://T/d/f.txt
tree: phar://T/d/g.txt
tree: phar://T/d/h.txt
tree: phar://T/m.txt
