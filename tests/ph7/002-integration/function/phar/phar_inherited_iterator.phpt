--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: Phar and PharData inherit the directory iterator, they do not restate it
--DESCRIPTION--
php declares none of the iteration on the two archive classes: rewind, valid,
key, current, next, getFilename, getPathname, hasChildren and getChildren are
the parent iterator's, so Reflection reports them inherited with the parent's
signature, a subclass's variance fatal names the parent's declaration, and
`hasChildren()` takes `$allowLinks`. PharData states its own stub where a tar
has no alias or stub: `bool` answers and a fourth constructor parameter.
--INI--
phar.readonly=0
--FILE--
<?php
foreach (['Phar', 'PharData'] as $c) {
    foreach (['rewind', 'valid', 'key', 'current', 'next', 'getFilename',
              'getPathname', 'hasChildren', 'getChildren'] as $m) {
        $r = new ReflectionMethod($c, $m);
        $p = array_map(fn($x) => $x->getType() . ' $' . $x->getName(), $r->getParameters());
        echo $c, '::', $m, ' declared by ', $r->class, ' (', implode(', ', $p), '): ',
            $r->getTentativeReturnType(), "\n";
    }
}
foreach (['__construct', 'setAlias', 'setDefaultStub', 'setStub'] as $m) {
    foreach (['Phar', 'PharData'] as $c) {
        $r = new ReflectionMethod($c, $m);
        echo $c, '::', $m, ' ', $r->getNumberOfParameters(), ' ',
            var_export((string) $r->getReturnType(), true), ' ',
            var_export((string) $r->getTentativeReturnType(), true), "\n";
    }
}

$f = sys_get_temp_dir() . '/phlt-pharinh-' . getmypid() . '.phar';
@unlink($f);
$p = new Phar($f);
$p['a.txt'] = 'A';
$p['d/b.txt'] = 'B';
unset($p);
$p = new Phar($f);
echo "as string: ", $p, "\n";
foreach ($p as $k => $v) {
    echo basename($k), ' ', get_class($v), ' ', $p->getFilename(), ' ',
        var_export($p->hasChildren(), true), ' ', var_export($p->hasChildren(true), true), "\n";
}
unset($p);
Phar::unlinkArchive($f);

eval('class MyPhar extends Phar { function current($a) {} }');
--EXPECTF--
Phar::rewind declared by FilesystemIterator (): void
Phar::valid declared by DirectoryIterator (): bool
Phar::key declared by FilesystemIterator (): string
Phar::current declared by FilesystemIterator (): SplFileInfo|FilesystemIterator|string
Phar::next declared by DirectoryIterator (): void
Phar::getFilename declared by DirectoryIterator (): string
Phar::getPathname declared by SplFileInfo (): string
Phar::hasChildren declared by RecursiveDirectoryIterator (bool $allowLinks): bool
Phar::getChildren declared by RecursiveDirectoryIterator (): RecursiveDirectoryIterator
PharData::rewind declared by FilesystemIterator (): void
PharData::valid declared by DirectoryIterator (): bool
PharData::key declared by FilesystemIterator (): string
PharData::current declared by FilesystemIterator (): SplFileInfo|FilesystemIterator|string
PharData::next declared by DirectoryIterator (): void
PharData::getFilename declared by DirectoryIterator (): string
PharData::getPathname declared by SplFileInfo (): string
PharData::hasChildren declared by RecursiveDirectoryIterator (bool $allowLinks): bool
PharData::getChildren declared by RecursiveDirectoryIterator (): RecursiveDirectoryIterator
Phar::__construct 3 '' ''
PharData::__construct 4 '' ''
Phar::setAlias 1 '' 'true'
PharData::setAlias 1 '' 'bool'
Phar::setDefaultStub 2 '' 'true'
PharData::setDefaultStub 2 '' 'bool'
Phar::setStub 2 '' 'true'
PharData::setStub 2 'true' ''
as string: a.txt
a.txt PharFileInfo a.txt false false
d PharFileInfo d true true
%s Fatal error:  Declaration of MyPhar::current($a) must be compatible with FilesystemIterator::current(): SplFileInfo|FilesystemIterator|string in %A : eval()'d code on line 1%A
