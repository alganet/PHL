--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a url that names no archive is refused by its url
--DESCRIPTION--
php's phar url parser refuses a url whose archive part names nothing -- no
open archive's alias, no file on disk -- before any opener runs, and the
sentence names the url as it was written, scheme spelling included. Every
reading door says it; a directory opener adds its own line beneath, and php
joins a wrapper's two messages with a newline into the one warning (or the
one exception a directory iterator promotes it to).
--INI--
include_path=.
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "  warn: $msg\n"; return true; });
$urls = ['phar://nosuch.phar/x.txt', 'phar://nosuch.phar/', 'phar://nosuch/x.txt',
         'phar://./sub/nosuch.phar/x', 'PHAR://nosuch.phar/x.txt'];
foreach ($urls as $u) {
    echo "== $u\n";
    $doors = [
        'file_get_contents' => fn() => file_get_contents($u),
        'fopen' => fn() => fopen($u, 'r'),
        'file' => fn() => file($u),
        'readfile' => fn() => readfile($u),
        'copy' => fn() => copy($u, 'phar://nosuch.phar/y.txt'),
        'touch' => fn() => touch($u),
        'include' => fn() => include $u,
        'opendir' => fn() => opendir($u),
        'dir' => fn() => dir($u),
        'scandir' => fn() => scandir($u),
        'DirectoryIterator' => fn() => new DirectoryIterator($u),
        'FilesystemIterator' => fn() => new FilesystemIterator($u),
        'RecursiveDirectoryIterator' => fn() => new RecursiveDirectoryIterator($u),
    ];
    foreach ($doors as $k => $f) {
        echo "$k\n";
        try {
            var_dump($f());
        } catch (Throwable $e) {
            echo '  ', get_class($e), ': ', $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECT--
== phar://nosuch.phar/x.txt
file_get_contents
  warn: file_get_contents(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
bool(false)
fopen
  warn: fopen(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
bool(false)
file
  warn: file(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
bool(false)
readfile
  warn: readfile(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
bool(false)
copy
  warn: copy(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
bool(false)
touch
  warn: touch(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
bool(false)
include
  warn: include(phar://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
  warn: include(): Failed opening 'phar://nosuch.phar/x.txt' for inclusion (include_path='.')
bool(false)
opendir
  warn: opendir(phar://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
phar url "phar://nosuch.phar/x.txt" is unknown
bool(false)
dir
  warn: dir(phar://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
phar url "phar://nosuch.phar/x.txt" is unknown
bool(false)
scandir
  warn: scandir(phar://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
phar url "phar://nosuch.phar/x.txt" is unknown
  warn: scandir(): (errno 2): No such file or directory
bool(false)
DirectoryIterator
  UnexpectedValueException: DirectoryIterator::__construct(phar://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
phar url "phar://nosuch.phar/x.txt" is unknown
FilesystemIterator
  UnexpectedValueException: FilesystemIterator::__construct(phar://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
phar url "phar://nosuch.phar/x.txt" is unknown
RecursiveDirectoryIterator
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/x.txt"
phar url "phar://nosuch.phar/x.txt" is unknown
== phar://nosuch.phar/
file_get_contents
  warn: file_get_contents(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
bool(false)
fopen
  warn: fopen(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
bool(false)
file
  warn: file(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
bool(false)
readfile
  warn: readfile(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
bool(false)
copy
  warn: copy(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
bool(false)
touch
  warn: touch(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
bool(false)
include
  warn: include(phar://nosuch.phar/): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
  warn: include(): Failed opening 'phar://nosuch.phar/' for inclusion (include_path='.')
bool(false)
opendir
  warn: opendir(phar://nosuch.phar/): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
phar url "phar://nosuch.phar/" is unknown
bool(false)
dir
  warn: dir(phar://nosuch.phar/): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
phar url "phar://nosuch.phar/" is unknown
bool(false)
scandir
  warn: scandir(phar://nosuch.phar/): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
phar url "phar://nosuch.phar/" is unknown
  warn: scandir(): (errno 2): No such file or directory
bool(false)
DirectoryIterator
  UnexpectedValueException: DirectoryIterator::__construct(phar://nosuch.phar/): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
phar url "phar://nosuch.phar/" is unknown
FilesystemIterator
  UnexpectedValueException: FilesystemIterator::__construct(phar://nosuch.phar/): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
phar url "phar://nosuch.phar/" is unknown
RecursiveDirectoryIterator
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://nosuch.phar/): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch.phar/"
phar url "phar://nosuch.phar/" is unknown
== phar://nosuch/x.txt
file_get_contents
  warn: file_get_contents(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
bool(false)
fopen
  warn: fopen(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
bool(false)
file
  warn: file(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
bool(false)
readfile
  warn: readfile(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
bool(false)
copy
  warn: copy(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
bool(false)
touch
  warn: touch(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
bool(false)
include
  warn: include(phar://nosuch/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
  warn: include(): Failed opening 'phar://nosuch/x.txt' for inclusion (include_path='.')
bool(false)
opendir
  warn: opendir(phar://nosuch/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
phar url "phar://nosuch/x.txt" is unknown
bool(false)
dir
  warn: dir(phar://nosuch/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
phar url "phar://nosuch/x.txt" is unknown
bool(false)
scandir
  warn: scandir(phar://nosuch/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
phar url "phar://nosuch/x.txt" is unknown
  warn: scandir(): (errno 2): No such file or directory
bool(false)
DirectoryIterator
  UnexpectedValueException: DirectoryIterator::__construct(phar://nosuch/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
phar url "phar://nosuch/x.txt" is unknown
FilesystemIterator
  UnexpectedValueException: FilesystemIterator::__construct(phar://nosuch/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
phar url "phar://nosuch/x.txt" is unknown
RecursiveDirectoryIterator
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://nosuch/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "phar://nosuch/x.txt"
phar url "phar://nosuch/x.txt" is unknown
== phar://./sub/nosuch.phar/x
file_get_contents
  warn: file_get_contents(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
bool(false)
fopen
  warn: fopen(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
bool(false)
file
  warn: file(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
bool(false)
readfile
  warn: readfile(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
bool(false)
copy
  warn: copy(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
bool(false)
touch
  warn: touch(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
bool(false)
include
  warn: include(phar://./sub/nosuch.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
  warn: include(): Failed opening 'phar://./sub/nosuch.phar/x' for inclusion (include_path='.')
bool(false)
opendir
  warn: opendir(phar://./sub/nosuch.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
phar url "phar://./sub/nosuch.phar/x" is unknown
bool(false)
dir
  warn: dir(phar://./sub/nosuch.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
phar url "phar://./sub/nosuch.phar/x" is unknown
bool(false)
scandir
  warn: scandir(phar://./sub/nosuch.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
phar url "phar://./sub/nosuch.phar/x" is unknown
  warn: scandir(): (errno 2): No such file or directory
bool(false)
DirectoryIterator
  UnexpectedValueException: DirectoryIterator::__construct(phar://./sub/nosuch.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
phar url "phar://./sub/nosuch.phar/x" is unknown
FilesystemIterator
  UnexpectedValueException: FilesystemIterator::__construct(phar://./sub/nosuch.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
phar url "phar://./sub/nosuch.phar/x" is unknown
RecursiveDirectoryIterator
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://./sub/nosuch.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://./sub/nosuch.phar/x"
phar url "phar://./sub/nosuch.phar/x" is unknown
== PHAR://nosuch.phar/x.txt
file_get_contents
  warn: file_get_contents(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
bool(false)
fopen
  warn: fopen(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
bool(false)
file
  warn: file(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
bool(false)
readfile
  warn: readfile(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
bool(false)
copy
  warn: copy(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
bool(false)
touch
  warn: touch(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
bool(false)
include
  warn: include(PHAR://nosuch.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
  warn: include(): Failed opening 'PHAR://nosuch.phar/x.txt' for inclusion (include_path='.')
bool(false)
opendir
  warn: opendir(PHAR://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
phar url "PHAR://nosuch.phar/x.txt" is unknown
bool(false)
dir
  warn: dir(PHAR://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
phar url "PHAR://nosuch.phar/x.txt" is unknown
bool(false)
scandir
  warn: scandir(PHAR://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
phar url "PHAR://nosuch.phar/x.txt" is unknown
  warn: scandir(): (errno 2): No such file or directory
bool(false)
DirectoryIterator
  UnexpectedValueException: DirectoryIterator::__construct(PHAR://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
phar url "PHAR://nosuch.phar/x.txt" is unknown
FilesystemIterator
  UnexpectedValueException: FilesystemIterator::__construct(PHAR://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
phar url "PHAR://nosuch.phar/x.txt" is unknown
RecursiveDirectoryIterator
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(PHAR://nosuch.phar/x.txt): Failed to open directory: phar error: invalid url or non-existent phar "PHAR://nosuch.phar/x.txt"
phar url "PHAR://nosuch.phar/x.txt" is unknown
