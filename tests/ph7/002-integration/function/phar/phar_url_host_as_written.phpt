--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a url's archive is named as the url wrote it, and an alias is no file
--DESCRIPTION--
php keeps a phar url's archive part as written -- its host -- and every open
and path-operation sentence names that: an alias as such, a relative name
unexpanded (`e.tar`, `./e.tar`). Through an alias the write-mode doors hand
the host on as a FILE name to open or create, which an alias with no phar
extension never is, so fopen() for writing, mkdir(), rmdir() and rename()
all fail there while reads and unlink() go by the alias. An alias with no
slash after it is not one: `phar://al` is an archive named without its root.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharhost-' . getmypid();
@mkdir($d);
$cwd = getcwd();
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
$p = new Phar("$d/a.phar", 0, 'al');
$p['x.txt'] = 'hi';
$p['s/y.txt'] = 'yo';

echo "== through an alias\n";
foreach (['phar://al/', 'phar://al'] as $base) {
    foreach (['nope', '', 's', 'x.txt'] as $e) {
        $u = $base . $e;
        foreach (['r', 'r+', 'w'] as $m) {
            echo "$u [$m]\n";
            $h = fopen($u, $m);
            if ($h) { echo "  open\n"; fclose($h); }
        }
        echo "$u ops\n";
        var_dump(@stat($u) !== false);
        mkdir($u . 'mk');
        rmdir($u . 'rm');
        rename($u . 'x.txt', $u . 'y.txt');
        unlink($u . 'zz');
    }
}
var_dump(file_get_contents('phar://al/x.txt'));

echo "== relative names\n";
chdir($d);
$t = new PharData('e.tar');
$t['x'] = 'y';
unset($t);
foreach (['phar://e.tar/x', 'phar://./e.tar/x', 'phar://e.tar/nope', 'phar://rel.tar/x', 'phar://./rel.zip/x', 'phar://rel.txt/x'] as $u) {
    echo "$u\n";
    fopen($u, 'w');
    mkdir($u . 'mk');
    fopen($u, 'r');
}
chdir($cwd);

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
== through an alias
phar://al/nope [r]
  [2] fopen(phar://al/nope): Failed to open stream: phar error: "nope" is not a file in phar "al"
phar://al/nope [r+]
  [2] fopen(phar://al/nope): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/nope [w]
  [2] fopen(phar://al/nope): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/nope ops
  [2] stat(): stat failed for phar://al/nope
bool(false)
  [2] mkdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rmdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rename(): phar error: cannot rename "phar://al/nopex.txt" to "phar://al/nopey.txt": invalid or non-writable url "phar://al/nopex.txt"
  [2] unlink(): unlink of "phar://al/nopezz" failed, file does not exist
phar://al/ [r]
  [2] fopen(phar://al/): Failed to open stream: phar error: file "" in phar "al" must not be empty
phar://al/ [r+]
  [2] fopen(phar://al/): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/ [w]
  [2] fopen(phar://al/): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/ ops
bool(true)
  [2] mkdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rmdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rename(): phar error: cannot rename "phar://al/x.txt" to "phar://al/y.txt": invalid or non-writable url "phar://al/x.txt"
  [2] unlink(): unlink of "phar://al/zz" failed, file does not exist
phar://al/s [r]
  [2] fopen(phar://al/s): Failed to open stream: phar error: "s" is not a file in phar "al"
phar://al/s [r+]
  [2] fopen(phar://al/s): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/s [w]
  [2] fopen(phar://al/s): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/s ops
bool(true)
  [2] mkdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rmdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rename(): phar error: cannot rename "phar://al/sx.txt" to "phar://al/sy.txt": invalid or non-writable url "phar://al/sx.txt"
  [2] unlink(): unlink of "phar://al/szz" failed, file does not exist
phar://al/x.txt [r]
  open
phar://al/x.txt [r+]
  [2] fopen(phar://al/x.txt): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/x.txt [w]
  [2] fopen(phar://al/x.txt): Failed to open stream: Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
phar://al/x.txt ops
bool(true)
  [2] mkdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rmdir(): Cannot create phar 'al', file extension (or combination) not recognised or the directory does not exist
  [2] rename(): phar error: cannot rename "phar://al/x.txtx.txt" to "phar://al/x.txty.txt": invalid or non-writable url "phar://al/x.txtx.txt"
  [2] unlink(): unlink of "phar://al/x.txtzz" failed, file does not exist
phar://alnope [r]
  [2] fopen(phar://alnope): Failed to open stream: phar error: no directory in "phar://alnope", must have at least phar://alnope/ for root directory (always use full path to a new phar)
phar://alnope [r+]
  [2] fopen(phar://alnope): Failed to open stream: phar error: no directory in "phar://alnope", must have at least phar://alnope/ for root directory (always use full path to a new phar)
phar://alnope [w]
  [2] fopen(phar://alnope): Failed to open stream: phar error: no directory in "phar://alnope", must have at least phar://alnope/ for root directory (always use full path to a new phar)
phar://alnope ops
  [2] stat(): stat failed for phar://alnope
bool(false)
  [2] mkdir(): phar error: cannot create directory "phar://alnopemk", no phar archive specified
  [2] rmdir(): phar error: cannot remove directory "phar://alnoperm", no phar archive specified, or phar archive does not exist
  [2] rename(): phar error: cannot rename "phar://alnopex.txt" to "phar://alnopey.txt": invalid or non-writable url "phar://alnopex.txt"
  [2] unlink(): phar error: no directory in "phar://alnopezz", must have at least phar://alnopezz/ for root directory (always use full path to a new phar)
  [2] unlink(): phar error: unlink failed
phar://al [r]
  [2] fopen(phar://al): Failed to open stream: phar error: no directory in "phar://al", must have at least phar://al/ for root directory (always use full path to a new phar)
phar://al [r+]
  [2] fopen(phar://al): Failed to open stream: phar error: no directory in "phar://al", must have at least phar://al/ for root directory (always use full path to a new phar)
phar://al [w]
  [2] fopen(phar://al): Failed to open stream: phar error: no directory in "phar://al", must have at least phar://al/ for root directory (always use full path to a new phar)
phar://al ops
  [2] stat(): stat failed for phar://al
bool(false)
  [2] mkdir(): phar error: cannot create directory "phar://almk", no phar archive specified
  [2] rmdir(): phar error: cannot remove directory "phar://alrm", no phar archive specified, or phar archive does not exist
  [2] rename(): phar error: cannot rename "phar://alx.txt" to "phar://aly.txt": invalid or non-writable url "phar://alx.txt"
  [2] unlink(): phar error: no directory in "phar://alzz", must have at least phar://alzz/ for root directory (always use full path to a new phar)
  [2] unlink(): phar error: unlink failed
phar://als [r]
  [2] fopen(phar://als): Failed to open stream: phar error: no directory in "phar://als", must have at least phar://als/ for root directory (always use full path to a new phar)
phar://als [r+]
  [2] fopen(phar://als): Failed to open stream: phar error: no directory in "phar://als", must have at least phar://als/ for root directory (always use full path to a new phar)
phar://als [w]
  [2] fopen(phar://als): Failed to open stream: phar error: no directory in "phar://als", must have at least phar://als/ for root directory (always use full path to a new phar)
phar://als ops
  [2] stat(): stat failed for phar://als
bool(false)
  [2] mkdir(): phar error: cannot create directory "phar://alsmk", no phar archive specified
  [2] rmdir(): phar error: cannot remove directory "phar://alsrm", no phar archive specified, or phar archive does not exist
  [2] rename(): phar error: cannot rename "phar://alsx.txt" to "phar://alsy.txt": invalid or non-writable url "phar://alsx.txt"
  [2] unlink(): phar error: no directory in "phar://alszz", must have at least phar://alszz/ for root directory (always use full path to a new phar)
  [2] unlink(): phar error: unlink failed
phar://alx.txt [r]
  [2] fopen(phar://alx.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://alx.txt"
phar://alx.txt [r+]
  [2] fopen(phar://alx.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://alx.txt"
phar://alx.txt [w]
  [2] fopen(phar://alx.txt): Failed to open stream: Cannot create phar 'alx.txt', file extension (or combination) not recognised or the directory does not exist
phar://alx.txt ops
  [2] stat(): stat failed for phar://alx.txt
bool(false)
  [2] mkdir(): Cannot create phar 'alx.txtmk', file extension (or combination) not recognised or the directory does not exist
  [2] rmdir(): Cannot create phar 'alx.txtrm', file extension (or combination) not recognised or the directory does not exist
  [2] rename(): phar error: cannot rename "phar://alx.txtx.txt" to "phar://alx.txty.txt": invalid or non-writable url "phar://alx.txtx.txt"
  [2] unlink(): phar error: invalid url or non-existent phar "phar://alx.txtzz"
  [2] unlink(): phar error: unlink failed
string(2) "hi"
== relative names
phar://e.tar/x
  [2] fopen(phar://e.tar/x): Failed to open stream: Cannot create phar 'e.tar', file extension (or combination) not recognised or the directory does not exist
  [2] mkdir(): Cannot create phar 'e.tar', file extension (or combination) not recognised or the directory does not exist
phar://./e.tar/x
  [2] fopen(phar://./e.tar/x): Failed to open stream: Cannot create phar './e.tar', file extension (or combination) not recognised or the directory does not exist
  [2] mkdir(): Cannot create phar './e.tar', file extension (or combination) not recognised or the directory does not exist
phar://e.tar/nope
  [2] fopen(phar://e.tar/nope): Failed to open stream: Cannot create phar 'e.tar', file extension (or combination) not recognised or the directory does not exist
  [2] mkdir(): Cannot create phar 'e.tar', file extension (or combination) not recognised or the directory does not exist
  [2] fopen(phar://e.tar/nope): Failed to open stream: phar error: "nope" is not a file in phar "e.tar"
phar://rel.tar/x
  [2] fopen(phar://rel.tar/x): Failed to open stream: Cannot create phar 'rel.tar', file extension (or combination) not recognised or the directory does not exist
  [2] mkdir(): Cannot create phar 'rel.tar', file extension (or combination) not recognised or the directory does not exist
  [2] fopen(phar://rel.tar/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://rel.tar/x"
phar://./rel.zip/x
  [2] fopen(phar://./rel.zip/x): Failed to open stream: Cannot create phar './rel.zip', file extension (or combination) not recognised or the directory does not exist
  [2] mkdir(): Cannot create phar './rel.zip', file extension (or combination) not recognised or the directory does not exist
  [2] fopen(phar://./rel.zip/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://./rel.zip/x"
phar://rel.txt/x
  [2] fopen(phar://rel.txt/x): Failed to open stream: Cannot create phar 'rel.txt', file extension (or combination) not recognised or the directory does not exist
  [2] mkdir(): Cannot create phar 'rel.txt', file extension (or combination) not recognised or the directory does not exist
  [2] fopen(phar://rel.txt/x): Failed to open stream: phar error: invalid url or non-existent phar "phar://rel.txt/x"
