--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive's walk describes its current entry by the entry's phar:// url
--DESCRIPTION--
A Phar or PharData is a directory iterator over its own `phar://` url, so the
inherited SplFileInfo accessors describe the entry the walk stands on:
getPathname() is that entry's url at every depth (and nothing past the end),
getBasename(), getExtension(), getType(), isDir() and isFile() are the
entry's, getSubPath()/getSubPathname() name the route below the root, and a
key past the end is the directory's url with a trailing slash. Each used to
answer the bare entry, or the directory holding the archive.
--FILE--
<?php
$d = str_replace('\\', '/', sys_get_temp_dir()) . '/phl_phar_entry_path_' . getmypid();
@mkdir($d);
$d = strtr(realpath($d), '\\', '/');   /* the archive is known by its real path */
$w = new PharData("$d/a.tar");
$w->addFromString('x.txt', 'X');
$w->addFromString('sub/y.txt', 'Y');
$w->addFromString('sub/z/w.txt', 'W');
unset($w);
function show($label, $it) {
    global $d;
    echo $label, ':';
    foreach (['getPathname', 'getFilename', 'getBasename', 'getExtension', 'getType',
              'isDir', 'isFile', 'getRealPath', 'getSubPath', 'getSubPathname', 'key',
              '__toString'] as $m) {
        $v = $it->$m();
        echo ' ', $m, '=', var_export(is_string($v) ? str_replace($d, 'D', $v) : $v, true);
    }
    echo "\n";
}
$q = new PharData("$d/a.tar");
show('fresh', $q);
$q->next();
show('next', $q);
$q->rewind();
show('rewound', $q);
$c = $q->getChildren();
show('child', $c);
$c->next();
show('child next', $c);
show('grandchild', $c->getChildren());
$c->next();
show('child end', $c);
$q->next();
$q->next();
show('end', $q);
foreach (new RecursiveIteratorIterator($q, RecursiveIteratorIterator::SELF_FIRST) as $k => $v) {
    echo str_replace($d, 'D', $k), ' => ', str_replace($d, 'D', $v->getPathname()), "\n";
}
unset($q, $c);
unlink("$d/a.tar");
rmdir($d);
?>
--EXPECT--
fresh: getPathname='phar://D/a.tar/sub' getFilename='sub' getBasename='sub' getExtension='' getType='dir' isDir=true isFile=false getRealPath=false getSubPath='' getSubPathname='sub' key='phar://D/a.tar/sub' __toString='sub'
next: getPathname='phar://D/a.tar/x.txt' getFilename='x.txt' getBasename='x.txt' getExtension='txt' getType='file' isDir=false isFile=true getRealPath=false getSubPath='' getSubPathname='x.txt' key='phar://D/a.tar/x.txt' __toString='x.txt'
rewound: getPathname='phar://D/a.tar/sub' getFilename='sub' getBasename='sub' getExtension='' getType='dir' isDir=true isFile=false getRealPath=false getSubPath='' getSubPathname='sub' key='phar://D/a.tar/sub' __toString='sub'
child: getPathname='phar://D/a.tar/sub/y.txt' getFilename='y.txt' getBasename='y.txt' getExtension='txt' getType='file' isDir=false isFile=true getRealPath=false getSubPath='sub' getSubPathname='sub/y.txt' key='phar://D/a.tar/sub/y.txt' __toString='y.txt'
child next: getPathname='phar://D/a.tar/sub/z' getFilename='z' getBasename='z' getExtension='' getType='dir' isDir=true isFile=false getRealPath=false getSubPath='sub' getSubPathname='sub/z' key='phar://D/a.tar/sub/z' __toString='z'
grandchild: getPathname='phar://D/a.tar/sub/z/w.txt' getFilename='w.txt' getBasename='w.txt' getExtension='txt' getType='file' isDir=false isFile=true getRealPath=false getSubPath='sub/z' getSubPathname='sub/z/w.txt' key='phar://D/a.tar/sub/z/w.txt' __toString='w.txt'
child end: getPathname='' getFilename='' getBasename='' getExtension='' getType='dir' isDir=true isFile=false getRealPath=false getSubPath='sub' getSubPathname='sub/' key='phar://D/a.tar/sub/' __toString=''
end: getPathname='' getFilename='' getBasename='' getExtension='' getType='dir' isDir=true isFile=false getRealPath=false getSubPath='' getSubPathname='' key='phar://D/a.tar/' __toString=''
phar://D/a.tar/sub => phar://D/a.tar/sub
phar://D/a.tar/sub/y.txt => phar://D/a.tar/sub/y.txt
phar://D/a.tar/sub/z => phar://D/a.tar/sub/z
phar://D/a.tar/sub/z/w.txt => phar://D/a.tar/sub/z/w.txt
phar://D/a.tar/x.txt => phar://D/a.tar/x.txt
