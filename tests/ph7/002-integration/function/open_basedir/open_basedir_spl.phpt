--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir under SPL: SplFileInfo's stat questions throw the warning as a RuntimeException, the directory iterators as UnexpectedValueException, and GlobIterator and glob:// drop the matches outside the list
--FILE--
<?php
$D = __DIR__ . '/open_basedir_spl.d';
@mkdir($D); @mkdir("$D/in"); @mkdir("$D/out");
file_put_contents("$D/out/f", "x");
file_put_contents("$D/in/g", "mine");
$N = str_replace('\\', '/', $D);
$norm = fn($s) => str_replace($N, 'D', str_replace('\\', '/', (string)$s));
set_error_handler(function ($n, $s) use ($norm) { echo "  W: ", $norm($s), "\n"; return true; });
ini_set('open_basedir', "$D/in");
$fi = new SplFileInfo("$D/out/f");
foreach (['getSize', 'getMTime', 'getPerms', 'getType', 'isFile', 'isDir', 'isReadable', 'isWritable', 'openFile'] as $m) {
    try {
        var_dump($fi->$m());
    } catch (Throwable $e) {
        echo get_class($e), ": ", $norm($e->getMessage()), "\n";
    }
}
echo "inside: ", (new SplFileInfo("$D/in/g"))->getSize(), "\n";
foreach (['DirectoryIterator', 'FilesystemIterator', 'RecursiveDirectoryIterator'] as $c) {
    try {
        new $c("$D/out");
    } catch (Throwable $e) {
        echo get_class($e), ": ", $norm($e->getMessage()), "\n";
    }
}
try {
    new SplFileObject("$D/out/f");
} catch (Throwable $e) {
    echo get_class($e), ": ", $norm($e->getMessage()), "\n";
}
echo "GlobIterator drops what it may not see: ", count(new GlobIterator("$D/*")), "\n";
$seen = [];
foreach (new DirectoryIterator("glob://$D/*") as $e) {
    $seen[] = $e->getFilename();
}
echo "glob:// too: ", implode(',', $seen), "\n";
--CLEAN--
<?php
$D = __DIR__ . "/open_basedir_spl.d";
$w = function ($p) use (&$w) { if (is_dir($p) && !is_link($p)) { foreach (scandir($p) as $e) { if ($e !== "." && $e !== "..") { $w("$p/$e"); } } rmdir($p); } elseif (file_exists($p) || is_link($p)) { unlink($p); } };
$w($D);
--EXPECT--
RuntimeException: SplFileInfo::getSize(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::getMTime(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::getPerms(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::getType(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::isFile(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::isDir(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::isReadable(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::isWritable(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
RuntimeException: SplFileInfo::openFile(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
inside: 4
UnexpectedValueException: DirectoryIterator::__construct(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
UnexpectedValueException: FilesystemIterator::__construct(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
UnexpectedValueException: RecursiveDirectoryIterator::__construct(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
RuntimeException: SplFileObject::__construct(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
GlobIterator drops what it may not see: 1
glob:// too: in
