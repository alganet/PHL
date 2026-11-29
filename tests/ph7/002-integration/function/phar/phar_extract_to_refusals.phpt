--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PharData::extractTo() refuses an existing path, a missing name and an unmakeable directory as php does
--EXTENSIONS--
phar
--INI--
display_errors=1
log_errors=0
html_errors=0
phar.readonly=0
--FILE--
<?php
$d = __DIR__ . '/phar_extract_to_refusals.d';
@mkdir($d);
function t($l, $f) {
    try { var_dump($f()); }
    catch (Throwable $e) { echo "$l: ", get_class($e), ': ', str_replace([__DIR__, strtr(__DIR__, '/', '\\'), strtr(__DIR__, '\\', '/')], 'D', $e->getMessage()), "\n"; }
}
function ls($dir) {
    $o = [];
    $it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($dir, FilesystemIterator::SKIP_DOTS), RecursiveIteratorIterator::SELF_FIRST);
    foreach ($it as $f) {
        $o[] = strtr(substr($f->getPathname(), strlen($dir)), '\\', '/') . ($f->isDir() ? '/' : '=' . file_get_contents($f));
    }
    sort($o);
    echo implode(' ', $o), "\n";
}
$p = new PharData("$d/a.tar");
$p['x.txt'] = 'X';
$p['sub/y.txt'] = 'Y';
$p['sub/z/w.txt'] = 'W';
$p->addEmptyDir('emp');
t(1, fn() => $p->extractTo("$d/o1"));  ls("$d/o1");
t(2, fn() => $p->extractTo("$d/o1"));
t(3, fn() => $p->extractTo("$d/o1", null, true));
t(4, fn() => $p->extractTo("$d/o2", 'sub/'));  ls("$d/o2");
t(5, fn() => $p->extractTo("$d/o3", 'nope'));
t(6, fn() => $p->extractTo("$d/o3", ['x.txt', 'nope']));
t(7, fn() => $p->extractTo("$d/o4", []));
t(8, fn() => $p->extractTo("$d/o4", [1]));
file_put_contents("$d/plain", 'p');
t(9, fn() => $p->extractTo("$d/plain"));
t(10, fn() => $p->extractTo(""));
t(11, fn() => $p->extractTo("$d/o5", 'sub'));
t(12, fn() => $p->extractTo("$d/o6", 'emp'));  ls("$d/o6");
t(13, fn() => $p->extractTo("$d/o7", ['sub/y.txt', 'sub/y.txt']));
t(14, fn() => $p->extractTo("$d/o8", ''));
t(15, fn() => $p->extractTo("$d/o9/x/y/", 'x.txt'));  ls("$d/o9");
@mkdir("$d/o10/x.txt", 0777, true);
t(16, fn() => $p->extractTo("$d/o10", 'x.txt', true));
file_put_contents("$d/o11", 'f');
t(17, fn() => $p->extractTo("$d/o11/deeper"));
?>
--CLEAN--
<?php
$d = __DIR__ . '/phar_extract_to_refusals.d';
$it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($d, FilesystemIterator::SKIP_DOTS), RecursiveIteratorIterator::CHILD_FIRST);
foreach ($it as $f) { $f->isDir() ? rmdir($f) : unlink($f); }
rmdir($d);
?>
--EXPECTF--
bool(true)
/sub/ /sub/y.txt=Y /sub/z/ /sub/z/w.txt=W /x.txt=X
2: PharException: Extraction from phar "D/phar_extract_to_refusals.d/a.tar" failed: Cannot extract "x.txt" to "D/phar_extract_to_refusals.d/o1/x.txt", path already exists
bool(true)
bool(true)
/sub/ /sub/y.txt=Y /sub/z/ /sub/z/w.txt=W
5: PharException: phar error: attempted to extract non-existent file or directory "nope" from phar "D/phar_extract_to_refusals.d/a.tar"
6: PharException: phar error: attempted to extract non-existent file or directory "nope" from phar "D/phar_extract_to_refusals.d/a.tar"
bool(false)
8: InvalidArgumentException: Invalid argument, array of filenames to extract contains non-string value
9: RuntimeException: Unable to use path "D/phar_extract_to_refusals.d/plain" for extraction, it is a file, must be a directory
10: InvalidArgumentException: Invalid argument, extraction path must be non-zero length
11: PharException: phar error: attempted to extract non-existent file or directory "sub" from phar "D/phar_extract_to_refusals.d/a.tar"
bool(true)

13: PharException: Extraction from phar "D/phar_extract_to_refusals.d/a.tar" failed: Cannot extract "sub/y.txt" to "D/phar_extract_to_refusals.d/o7/sub/y.txt", path already exists
14: PharException: phar error: attempted to extract non-existent file or directory "" from phar "D/phar_extract_to_refusals.d/a.tar"
bool(true)
/x/ /x/y/ /x/y/x.txt=X

Warning: PharData::extractTo(%s/phar_extract_to_refusals.d/o10/x.txt): Failed to open stream: %A in %s on line %d
16: PharException: Extraction from phar "D/phar_extract_to_refusals.d/a.tar" failed: Cannot extract "x.txt", could not open for writing "D/phar_extract_to_refusals.d/o10/x.txt"
17: RuntimeException: Unable to create path "D/phar_extract_to_refusals.d/o11/deeper" for extraction
