--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: getChildren() runs the constructor on the entry's phar:// url
--DESCRIPTION--
php's getChildren() is `new static(<the entry's url>, <the flags>)`, so it
never asks whether the entry is a directory: a FILE entry's url is the
constructor's own refusal, and past the end the walk's directory joined with
an empty name opens that directory over again, under a sub path ending in
`/`. A subclass's constructor runs on every descent. The constructor takes
a `phar://<archive>/<dir>` url and walks from that directory with no sub
path, so its sub pathname is the bare entry name; a url naming no archive,
or an executable Phar over a tar, is refused as a url.
--FILE--
<?php
$t = sys_get_temp_dir() . '/phlt-pharkids-' . getmypid() . '.tar';
@unlink($t);
$p = new PharData($t);
$p->addFromString('a.txt', 'A');
$p->addFromString('d/b.txt', 'B');
$p->addFromString('d/e/c.txt', 'C');
unset($p);
// An archive's urls spell its path with `/`, the temp directory may not.
function s($x) { global $t; return str_replace([$t, strtr($t, '\\', '/')], 'T', $x); }
function walk($it, $ind = '') {
    for ($it->rewind(); $it->valid(); $it->next()) {
        echo $ind, s($it->key()), ' sub=', $it->getSubPath(), ' subn=', $it->getSubPathname(), "\n";
        try {
            $c = $it->getChildren();
            echo $ind, '  child of ', get_class($c), "\n";
            walk($c, "$ind    ");
        } catch (UnexpectedValueException $e) {
            echo $ind, '  ', s($e->getMessage()), "\n";
        }
    }
    echo $ind, 'end sub=', $it->getSubPath(), ' subn=', $it->getSubPathname(), ' key=', s($it->key()), "\n";
    $c = $it->getChildren();
    echo $ind, 'past the end: ', s($c->key()), ' sub=', $c->getSubPath(), ' subn=', $c->getSubPathname(), "\n";
}
walk(new PharData($t));

echo "-- url\n";
foreach (["phar://$t/d", "phar://$t/d/", "phar://$t/d/e", "phar://$t/x/../d", "PHAR://$t/d",
          "phar://$t/a.txt/", "phar://$t/nope", "phar://$t"] as $u) {
    try {
        $q = new PharData($u);
        echo s($u), ' => ', s($q->key()), ' sub=', $q->getSubPath(), ' subn=', $q->getSubPathname(),
            ' count=', count($q), ' path=', s($q->getPath()), "\n";
    } catch (Throwable $e) {
        echo s($u), ' => ', get_class($e), ': ', s($e->getMessage()), "\n";
    }
}
foreach (["phar://$t", "phar://$t.none/d"] as $u) {
    try {
        new Phar($u);
    } catch (Throwable $e) {
        echo s($u), ' => ', get_class($e), ': ', s($e->getMessage()), "\n";
    }
}
var_dump(file_exists("$t.none"));

echo "-- subclass\n";
class MP extends PharData {
    function __construct($f, $fl = 0) {
        echo 'ctor ', s($f), ' ', $fl, "\n";
        parent::__construct($f, $fl);
    }
}
$m = new MP($t, FilesystemIterator::SKIP_DOTS | FilesystemIterator::UNIX_PATHS | FilesystemIterator::KEY_AS_PATHNAME);
foreach ($m as $k => $v) {
    try {
        $c = $m->getChildren();
        echo get_class($c), ' sub=', $c->getSubPath(), "\n";
    } catch (UnexpectedValueException $e) {
        echo s($e->getMessage()), "\n";
    }
}
unset($m, $c, $q);
Phar::unlinkArchive($t);
?>
--EXPECT--
phar://T/a.txt sub= subn=a.txt
  RecursiveDirectoryIterator::__construct(phar://T/a.txt): Failed to open directory: operation failed
phar://T/d sub= subn=d
  child of PharData
    phar://T/d/b.txt sub=d subn=d/b.txt
      RecursiveDirectoryIterator::__construct(phar://T/d/b.txt): Failed to open directory: operation failed
    phar://T/d/e sub=d subn=d/e
      child of PharData
        phar://T/d/e/c.txt sub=d/e subn=d/e/c.txt
          RecursiveDirectoryIterator::__construct(phar://T/d/e/c.txt): Failed to open directory: operation failed
        end sub=d/e subn=d/e/ key=phar://T/d/e/
        past the end: phar://T/d/e/c.txt sub=d/e/ subn=d/e//c.txt
    end sub=d subn=d/ key=phar://T/d/
    past the end: phar://T/d/b.txt sub=d/ subn=d//b.txt
end sub= subn= key=phar://T/
past the end: phar://T/a.txt sub= subn=/a.txt
-- url
phar://T/d => phar://T/d/b.txt sub= subn=b.txt count=3 path=T
phar://T/d/ => phar://T/d/b.txt sub= subn=b.txt count=3 path=T
phar://T/d/e => phar://T/d/e/c.txt sub= subn=c.txt count=3 path=T
phar://T/x/../d => phar://T/d/b.txt sub= subn=b.txt count=3 path=T
PHAR://T/d => phar://T/d/b.txt sub= subn=b.txt count=3 path=T
phar://T/a.txt/ => UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://T/a.txt): Failed to open directory: operation failed
phar://T/nope => UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://T/nope): Failed to open directory: operation failed
phar://T => phar://T/a.txt sub= subn=a.txt count=3 path=T
phar://T => UnexpectedValueException: Cannot create a phar archive from a URL like "phar://T". Phar objects can only be created from local files
phar://T.none/d => UnexpectedValueException: Cannot create a phar archive from a URL like "phar://T.none/d". Phar objects can only be created from local files
bool(false)
-- subclass
ctor T 12288
ctor phar://T/a.txt 12288
RecursiveDirectoryIterator::__construct(phar://T/a.txt): Failed to open directory: operation failed
ctor phar://T/d 12288
MP sub=d
