--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir under ZipArchive: open(), addFile()'s source and extractTo()'s destination are each refused with php's warning and false
--SKIPIF--
<?php
if (!class_exists('ZipArchive')) {
    die("skip this php has no ext/zip\n");
}
--FILE--
<?php
$D = __DIR__ . '/open_basedir_zip.d';
@mkdir($D); @mkdir("$D/in"); @mkdir("$D/out");
file_put_contents("$D/out/f.xml", "<a/>");
file_put_contents("$D/in/g.xml", "<b/>");
$N = str_replace('\\', '/', $D);
$norm = fn($s) => str_replace($N, 'D', str_replace('\\', '/', (string)$s));
set_error_handler(function ($n, $s) use ($norm) { echo "  W: ", $norm($s), "\n"; return true; });
ini_set('open_basedir', "$D/in");
$o = "$D/out/f.xml";
$calls = [
    'ZipArchive::open' => fn() => (new ZipArchive)->open("$D/out/z.zip", ZipArchive::CREATE),
    'ZipArchive::addFile' => fn() => (function () use ($D, $o) { $z = new ZipArchive; $z->open("$D/in/z.zip", ZipArchive::CREATE); return $z->addFile($o, 'f'); })(),
    'ZipArchive::extractTo' => fn() => (function () use ($D) { $z = new ZipArchive; $z->open("$D/in/y.zip", ZipArchive::CREATE); $z->addFromString('a', 'b'); $z->close(); $z->open("$D/in/y.zip"); return $z->extractTo("$D/out/ex"); })(),
];
foreach ($calls as $name => $f) {
    echo "$name:\n";
    try {
        $r = $f();
        echo "  = ", is_object($r) ? get_class($r) : (is_resource($r) ? 'resource' : var_export($r, true)), "\n";
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $norm($e->getMessage()), "\n";
    }
}
--CLEAN--
<?php
$D = __DIR__ . "/open_basedir_zip.d";
$w = function ($p) use (&$w) { if (is_dir($p) && !is_link($p)) { foreach (scandir($p) as $e) { if ($e !== "." && $e !== "..") { $w("$p/$e"); } } rmdir($p); } elseif (file_exists($p) || is_link($p)) { unlink($p); } };
$w($D);
--EXPECT--
ZipArchive::open:
  W: ZipArchive::open(): open_basedir restriction in effect. File(D/out/z.zip) is not within the allowed path(s): (D/in)
  = false
ZipArchive::addFile:
  W: ZipArchive::addFile(): open_basedir restriction in effect. File(D/out/f.xml) is not within the allowed path(s): (D/in)
  = false
ZipArchive::extractTo:
  W: ZipArchive::extractTo(): open_basedir restriction in effect. File(D/out/ex) is not within the allowed path(s): (D/in)
  = false
