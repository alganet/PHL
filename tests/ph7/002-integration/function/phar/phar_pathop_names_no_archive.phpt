--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: unlink, rename, mkdir and rmdir over a url that names no archive
--DESCRIPTION--
php's four path doors split a url no open archive answers themselves, each
in its own mode, and each refuses it in its own words. unlink() reads the
archive, so it says why the url named none and then that it failed; the
other three are write-mode urls, refused under phar.readonly before the
name is looked at -- unless the splitter took no archive name at all. A url
with no extension-shaped component is an archive given without its root
directory to php, a sentence the reading doors share.
--INI--
phar.readonly=1
--FILE--
<?php
$norm = function ($s) {
    $s = strtr($s, '\\', '/');
    return str_replace(strtr(__DIR__, '\\', '/'), 'D', $s);
};
set_error_handler(function ($no, $msg) use ($norm) { echo "  warn: ", $norm($msg), "\n"; return true; });
$urls = ['phar://nosuch/x', 'phar://nosuch', 'PHAR://nosuch/x', 'phar://http://a.b/c',
         'phar://' . __DIR__ . '/.hid/x', 'phar://' . __DIR__ . '/nope.phar/x',
         'phar://' . __DIR__ . '/nope.tar/x', 'phar://' . __DIR__ . '/missing.txt/x'];
foreach ($urls as $u) {
    echo '== ', $norm($u), "\n";
    $doors = [
        'unlink' => fn() => unlink($u),
        'mkdir' => fn() => mkdir($u),
        'rmdir' => fn() => rmdir($u),
        'rename' => fn() => rename($u, $u . 'y'),
        'file_get_contents' => fn() => file_get_contents($u),
        'opendir' => fn() => opendir($u),
    ];
    foreach ($doors as $k => $f) {
        echo "$k\n";
        var_dump($f());
    }
}
var_dump(file_exists(__DIR__ . '/nope.phar'), file_exists(__DIR__ . '/nope.tar'));
?>
--EXPECT--
== phar://nosuch/x
unlink
  warn: unlink(): phar error: no directory in "phar://nosuch/x", must have at least phar://nosuch/x/ for root directory (always use full path to a new phar)
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://nosuch/x", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "phar://nosuch/x", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://nosuch/x" to "phar://nosuch/xy": invalid or non-writable url "phar://nosuch/x"
bool(false)
file_get_contents
  warn: file_get_contents(phar://nosuch/x): Failed to open stream: phar error: no directory in "phar://nosuch/x", must have at least phar://nosuch/x/ for root directory (always use full path to a new phar)
bool(false)
opendir
  warn: opendir(phar://nosuch/x): Failed to open directory: phar error: no directory in "phar://nosuch/x", must have at least phar://nosuch/x/ for root directory (always use full path to a new phar)
phar url "phar://nosuch/x" is unknown
bool(false)
== phar://nosuch
unlink
  warn: unlink(): phar error: no directory in "phar://nosuch", must have at least phar://nosuch/ for root directory (always use full path to a new phar)
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://nosuch", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "phar://nosuch", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://nosuch" to "phar://nosuchy": invalid or non-writable url "phar://nosuch"
bool(false)
file_get_contents
  warn: file_get_contents(phar://nosuch): Failed to open stream: phar error: no directory in "phar://nosuch", must have at least phar://nosuch/ for root directory (always use full path to a new phar)
bool(false)
opendir
  warn: opendir(phar://nosuch): Failed to open directory: phar error: no directory in "phar://nosuch", must have at least phar://nosuch/ for root directory (always use full path to a new phar)
phar url "phar://nosuch" is unknown
bool(false)
== PHAR://nosuch/x
unlink
  warn: unlink(): phar error: no directory in "PHAR://nosuch/x", must have at least phar://nosuch/x/ for root directory (always use full path to a new phar)
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "PHAR://nosuch/x", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "PHAR://nosuch/x", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "PHAR://nosuch/x" to "PHAR://nosuch/xy": invalid or non-writable url "PHAR://nosuch/x"
bool(false)
file_get_contents
  warn: file_get_contents(PHAR://nosuch/x): Failed to open stream: phar error: no directory in "PHAR://nosuch/x", must have at least phar://nosuch/x/ for root directory (always use full path to a new phar)
bool(false)
opendir
  warn: opendir(PHAR://nosuch/x): Failed to open directory: phar error: no directory in "PHAR://nosuch/x", must have at least phar://nosuch/x/ for root directory (always use full path to a new phar)
phar url "PHAR://nosuch/x" is unknown
bool(false)
== phar://http://a.b/c
unlink
  warn: unlink(): phar error: no directory in "phar://http://a.b/c", must have at least phar://http://a.b/c/ for root directory (always use full path to a new phar)
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://http://a.b/c", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "phar://http://a.b/c", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://http://a.b/c" to "phar://http://a.b/cy": invalid or non-writable url "phar://http://a.b/c"
bool(false)
file_get_contents
  warn: file_get_contents(phar://http://a.b/c): Failed to open stream: phar error: no directory in "phar://http://a.b/c", must have at least phar://http://a.b/c/ for root directory (always use full path to a new phar)
bool(false)
opendir
  warn: opendir(phar://http://a.b/c): Failed to open directory: phar error: no directory in "phar://http://a.b/c", must have at least phar://http://a.b/c/ for root directory (always use full path to a new phar)
phar url "phar://http://a.b/c" is unknown
bool(false)
== phar://D/.hid/x
unlink
  warn: unlink(): phar error: no directory in "phar://D/.hid/x", must have at least phar://D/.hid/x/ for root directory (always use full path to a new phar)
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://D/.hid/x", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "phar://D/.hid/x", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/.hid/x" to "phar://D/.hid/xy": invalid or non-writable url "phar://D/.hid/x"
bool(false)
file_get_contents
  warn: file_get_contents(phar://D/.hid/x): Failed to open stream: phar error: no directory in "phar://D/.hid/x", must have at least phar://D/.hid/x/ for root directory (always use full path to a new phar)
bool(false)
opendir
  warn: opendir(phar://D/.hid/x): Failed to open directory: phar error: no directory in "phar://D/.hid/x", must have at least phar://D/.hid/x/ for root directory (always use full path to a new phar)
phar url "phar://D/.hid/x" is unknown
bool(false)
== phar://D/nope.phar/x
unlink
  warn: unlink(): phar error: invalid url or non-existent phar "phar://D/nope.phar/x"
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://D/nope.phar/x", write operations disabled
bool(false)
rmdir
  warn: rmdir(): phar error: cannot rmdir directory "phar://D/nope.phar/x", write operations disabled
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/nope.phar/x" to "phar://D/nope.phar/xy": invalid or non-writable url "phar://D/nope.phar/x"
bool(false)
file_get_contents
  warn: file_get_contents(phar://D/nope.phar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/nope.phar/x"
bool(false)
opendir
  warn: opendir(phar://D/nope.phar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://D/nope.phar/x"
phar url "phar://D/nope.phar/x" is unknown
bool(false)
== phar://D/nope.tar/x
unlink
  warn: unlink(): phar error: invalid url or non-existent phar "phar://D/nope.tar/x"
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://D/nope.tar/x", write operations disabled
bool(false)
rmdir
  warn: rmdir(): phar error: cannot rmdir directory "phar://D/nope.tar/x", write operations disabled
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/nope.tar/x" to "phar://D/nope.tar/xy": invalid or non-writable url "phar://D/nope.tar/x"
bool(false)
file_get_contents
  warn: file_get_contents(phar://D/nope.tar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/nope.tar/x"
bool(false)
opendir
  warn: opendir(phar://D/nope.tar/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://D/nope.tar/x"
phar url "phar://D/nope.tar/x" is unknown
bool(false)
== phar://D/missing.txt/x
unlink
  warn: unlink(): phar error: invalid url or non-existent phar "phar://D/missing.txt/x"
  warn: unlink(): phar error: unlink failed
bool(false)
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://D/missing.txt/x", write operations disabled
bool(false)
rmdir
  warn: rmdir(): phar error: cannot rmdir directory "phar://D/missing.txt/x", write operations disabled
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/missing.txt/x" to "phar://D/missing.txt/xy": invalid or non-writable url "phar://D/missing.txt/x"
bool(false)
file_get_contents
  warn: file_get_contents(phar://D/missing.txt/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/missing.txt/x"
bool(false)
opendir
  warn: opendir(phar://D/missing.txt/x): Failed to open directory: phar error: invalid url or non-existent phar "phar://D/missing.txt/x"
phar url "phar://D/missing.txt/x" is unknown
bool(false)
bool(false)
bool(false)
