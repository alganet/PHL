--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: mkdir, rmdir and rename create the archive a creatable name asks for
--DESCRIPTION--
php parses the url of mkdir(), rmdir() and rename() in write mode, and its
write-mode parser creates the archive a creatable name (`.phar`, `.phar.tar`)
asks for when none is there. The operation then runs against it, empty: a
directory made puts it on disk, while rmdir() and rename() report that their
source does not exist. unlink() reads, and creates nothing. The root is no
name at all to php's entry lookup, so mkdir() of it is refused as an empty
path, for an existing archive too.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharpathop-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
$ops = [
    'mkdir' => fn($u) => mkdir($u),
    'mkdir-r' => fn($u) => mkdir($u, 0777, true),
    'rmdir' => fn($u) => rmdir($u),
    'rename' => fn($u) => rename($u, $u . 'z'),
    'unlink' => fn($u) => unlink($u),
];
foreach ([0, 1] as $ro) {
    ini_set('phar.readonly', (string)$ro);
    foreach ($ops as $op => $f) {
        foreach (['a.phar/sub', 'b.phar/sub/deep', 'c.phar.tar/sub', 'd.tar/sub', 'e.phar/', 'f.phar'] as $s) {
            $s = "$op$ro-$s";
            echo "== readonly=$ro $s\n";
            var_dump($f("phar://$d/$s"));
        }
    }
}
ini_set('phar.readonly', '0');
clearstatcache();
$files = glob("$d/*");
sort($files);
foreach ($files as $f) {
    $p = new Phar($f);
    $l = [];
    foreach (new RecursiveIteratorIterator($p, RecursiveIteratorIterator::SELF_FIRST) as $k => $v) {
        $l[] = substr(strtr($k, '\\', '/'), strlen('phar://' . strtr($f, '\\', '/')));
    }
    echo basename($f), ": ", implode(' ', $l), "\n";
    unset($p);
}

echo "== root of an existing archive\n";
$p = new Phar("$d/full.phar"); $p['x/y.txt'] = '1'; unset($p);
var_dump(mkdir("phar://$d/full.phar/"), mkdir("phar://$d/full.phar/."), mkdir("phar://$d/full.phar/x"));
var_dump(rmdir("phar://$d/full.phar/"));

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
== readonly=0 mkdir0-a.phar/sub
bool(true)
== readonly=0 mkdir0-b.phar/sub/deep
bool(true)
== readonly=0 mkdir0-c.phar.tar/sub
bool(true)
== readonly=0 mkdir0-d.tar/sub
  [2] mkdir(): Cannot create phar 'D/mkdir0-d.tar', file extension (or combination) not recognised or the directory does not exist
bool(false)
== readonly=0 mkdir0-e.phar/
  [2] mkdir(): phar error: cannot create directory "" in phar "D/mkdir0-e.phar", phar error: invalid path "" must not be empty
bool(false)
== readonly=0 mkdir0-f.phar
  [2] mkdir(): phar error: cannot create directory "" in phar "D/mkdir0-f.phar", phar error: invalid path "" must not be empty
bool(false)
== readonly=0 mkdir-r0-a.phar/sub
bool(true)
== readonly=0 mkdir-r0-b.phar/sub/deep
bool(true)
== readonly=0 mkdir-r0-c.phar.tar/sub
bool(true)
== readonly=0 mkdir-r0-d.tar/sub
  [2] mkdir(): Cannot create phar 'D/mkdir-r0-d.tar', file extension (or combination) not recognised or the directory does not exist
bool(false)
== readonly=0 mkdir-r0-e.phar/
  [2] mkdir(): phar error: cannot create directory "" in phar "D/mkdir-r0-e.phar", phar error: invalid path "" must not be empty
bool(false)
== readonly=0 mkdir-r0-f.phar
  [2] mkdir(): phar error: cannot create directory "" in phar "D/mkdir-r0-f.phar", phar error: invalid path "" must not be empty
bool(false)
== readonly=0 rmdir0-a.phar/sub
  [2] rmdir(): phar error: cannot remove directory "sub" in phar "D/rmdir0-a.phar", directory does not exist
bool(false)
== readonly=0 rmdir0-b.phar/sub/deep
  [2] rmdir(): phar error: cannot remove directory "sub/deep" in phar "D/rmdir0-b.phar", directory does not exist
bool(false)
== readonly=0 rmdir0-c.phar.tar/sub
  [2] rmdir(): phar error: cannot remove directory "sub" in phar "D/rmdir0-c.phar.tar", directory does not exist
bool(false)
== readonly=0 rmdir0-d.tar/sub
  [2] rmdir(): Cannot create phar 'D/rmdir0-d.tar', file extension (or combination) not recognised or the directory does not exist
bool(false)
== readonly=0 rmdir0-e.phar/
  [2] rmdir(): phar error: cannot remove directory "" in phar "D/rmdir0-e.phar", directory does not exist
bool(false)
== readonly=0 rmdir0-f.phar
  [2] rmdir(): phar error: cannot remove directory "" in phar "D/rmdir0-f.phar", directory does not exist
bool(false)
== readonly=0 rename0-a.phar/sub
  [2] rename(): phar error: cannot rename "phar://D/rename0-a.phar/sub" to "phar://D/rename0-a.phar/subz" from extracted phar archive, source does not exist
bool(false)
== readonly=0 rename0-b.phar/sub/deep
  [2] rename(): phar error: cannot rename "phar://D/rename0-b.phar/sub/deep" to "phar://D/rename0-b.phar/sub/deepz" from extracted phar archive, source does not exist
bool(false)
== readonly=0 rename0-c.phar.tar/sub
  [2] rename(): phar error: cannot rename "phar://D/rename0-c.phar.tar/sub" to "phar://D/rename0-c.phar.tar/subz" from extracted phar archive, source does not exist
bool(false)
== readonly=0 rename0-d.tar/sub
  [2] rename(): phar error: cannot rename "phar://D/rename0-d.tar/sub" to "phar://D/rename0-d.tar/subz": invalid or non-writable url "phar://D/rename0-d.tar/sub"
bool(false)
== readonly=0 rename0-e.phar/
  [2] rename(): phar error: cannot rename "phar://D/rename0-e.phar/" to "phar://D/rename0-e.phar/z" from extracted phar archive, source does not exist
bool(false)
== readonly=0 rename0-f.phar
  [2] rename(): phar error: cannot rename "phar://D/rename0-f.phar" to "phar://D/rename0-f.pharz": invalid or non-writable url "phar://D/rename0-f.pharz"
bool(false)
== readonly=0 unlink0-a.phar/sub
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink0-a.phar/sub"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=0 unlink0-b.phar/sub/deep
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink0-b.phar/sub/deep"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=0 unlink0-c.phar.tar/sub
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink0-c.phar.tar/sub"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=0 unlink0-d.tar/sub
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink0-d.tar/sub"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=0 unlink0-e.phar/
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink0-e.phar/"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=0 unlink0-f.phar
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink0-f.phar"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=1 mkdir1-a.phar/sub
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir1-a.phar/sub", write operations disabled
bool(false)
== readonly=1 mkdir1-b.phar/sub/deep
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir1-b.phar/sub/deep", write operations disabled
bool(false)
== readonly=1 mkdir1-c.phar.tar/sub
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir1-c.phar.tar/sub", write operations disabled
bool(false)
== readonly=1 mkdir1-d.tar/sub
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir1-d.tar/sub", write operations disabled
bool(false)
== readonly=1 mkdir1-e.phar/
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir1-e.phar/", write operations disabled
bool(false)
== readonly=1 mkdir1-f.phar
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir1-f.phar", write operations disabled
bool(false)
== readonly=1 mkdir-r1-a.phar/sub
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir-r1-a.phar/sub", write operations disabled
bool(false)
== readonly=1 mkdir-r1-b.phar/sub/deep
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir-r1-b.phar/sub/deep", write operations disabled
bool(false)
== readonly=1 mkdir-r1-c.phar.tar/sub
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir-r1-c.phar.tar/sub", write operations disabled
bool(false)
== readonly=1 mkdir-r1-d.tar/sub
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir-r1-d.tar/sub", write operations disabled
bool(false)
== readonly=1 mkdir-r1-e.phar/
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir-r1-e.phar/", write operations disabled
bool(false)
== readonly=1 mkdir-r1-f.phar
  [2] mkdir(): phar error: cannot create directory "phar://D/mkdir-r1-f.phar", write operations disabled
bool(false)
== readonly=1 rmdir1-a.phar/sub
  [2] rmdir(): phar error: cannot rmdir directory "phar://D/rmdir1-a.phar/sub", write operations disabled
bool(false)
== readonly=1 rmdir1-b.phar/sub/deep
  [2] rmdir(): phar error: cannot rmdir directory "phar://D/rmdir1-b.phar/sub/deep", write operations disabled
bool(false)
== readonly=1 rmdir1-c.phar.tar/sub
  [2] rmdir(): phar error: cannot rmdir directory "phar://D/rmdir1-c.phar.tar/sub", write operations disabled
bool(false)
== readonly=1 rmdir1-d.tar/sub
  [2] rmdir(): phar error: cannot rmdir directory "phar://D/rmdir1-d.tar/sub", write operations disabled
bool(false)
== readonly=1 rmdir1-e.phar/
  [2] rmdir(): phar error: cannot rmdir directory "phar://D/rmdir1-e.phar/", write operations disabled
bool(false)
== readonly=1 rmdir1-f.phar
  [2] rmdir(): phar error: cannot rmdir directory "phar://D/rmdir1-f.phar", write operations disabled
bool(false)
== readonly=1 rename1-a.phar/sub
  [2] rename(): phar error: cannot rename "phar://D/rename1-a.phar/sub" to "phar://D/rename1-a.phar/subz": invalid or non-writable url "phar://D/rename1-a.phar/sub"
bool(false)
== readonly=1 rename1-b.phar/sub/deep
  [2] rename(): phar error: cannot rename "phar://D/rename1-b.phar/sub/deep" to "phar://D/rename1-b.phar/sub/deepz": invalid or non-writable url "phar://D/rename1-b.phar/sub/deep"
bool(false)
== readonly=1 rename1-c.phar.tar/sub
  [2] rename(): phar error: cannot rename "phar://D/rename1-c.phar.tar/sub" to "phar://D/rename1-c.phar.tar/subz": invalid or non-writable url "phar://D/rename1-c.phar.tar/sub"
bool(false)
== readonly=1 rename1-d.tar/sub
  [2] rename(): phar error: cannot rename "phar://D/rename1-d.tar/sub" to "phar://D/rename1-d.tar/subz": invalid or non-writable url "phar://D/rename1-d.tar/sub"
bool(false)
== readonly=1 rename1-e.phar/
  [2] rename(): phar error: cannot rename "phar://D/rename1-e.phar/" to "phar://D/rename1-e.phar/z": invalid or non-writable url "phar://D/rename1-e.phar/"
bool(false)
== readonly=1 rename1-f.phar
  [2] rename(): phar error: cannot rename "phar://D/rename1-f.phar" to "phar://D/rename1-f.pharz": invalid or non-writable url "phar://D/rename1-f.phar"
bool(false)
== readonly=1 unlink1-a.phar/sub
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink1-a.phar/sub"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=1 unlink1-b.phar/sub/deep
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink1-b.phar/sub/deep"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=1 unlink1-c.phar.tar/sub
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink1-c.phar.tar/sub"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=1 unlink1-d.tar/sub
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink1-d.tar/sub"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=1 unlink1-e.phar/
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink1-e.phar/"
  [2] unlink(): phar error: unlink failed
bool(false)
== readonly=1 unlink1-f.phar
  [2] unlink(): phar error: invalid url or non-existent phar "phar://D/unlink1-f.phar"
  [2] unlink(): phar error: unlink failed
bool(false)
mkdir-r0-a.phar: /sub
mkdir-r0-b.phar: /sub /sub/deep
mkdir-r0-c.phar.tar: /sub
mkdir0-a.phar: /sub
mkdir0-b.phar: /sub /sub/deep
mkdir0-c.phar.tar: /sub
== root of an existing archive
  [2] mkdir(): phar error: cannot create directory "" in phar "D/full.phar", phar error: invalid path "" must not be empty
  [2] mkdir(): phar error: cannot create directory "" in phar "D/full.phar", phar error: invalid path "" must not be empty
  [2] mkdir(): phar error: cannot create directory "x" in phar "D/full.phar", directory already exists
bool(false)
bool(false)
bool(false)
  [2] rmdir(): phar error: cannot remove directory "" in phar "D/full.phar", directory does not exist
bool(false)
