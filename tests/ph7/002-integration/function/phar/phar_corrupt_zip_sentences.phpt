--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a damaged zip is refused in php's words
--DESCRIPTION--
php's zip reader hunts the last `PK\5\6` within the final 64 KiB whose
comment runs exactly to the end of the file, then walks the central
directory record by record, and refuses with a whole sentence naming the
archive: `phar error: <reason> in zip-based phar "<path>"` -- a split
archive, a conflicting file count, a record without its magic, an encrypted
or nameless entry, a local header it cannot read or that names another
length, a compression method it does not take. Its local-header reasons
already start with `phar error: `, so php prints that prefix twice.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharzip-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
$z = new PharData("$d/src.zip"); $z['a.txt'] = str_repeat('x', 100); $z['b.txt'] = 'yy'; $z->setMetadata('meta'); unset($z);
$b = file_get_contents("$d/src.zip");
$cd = strrpos($b, "PK\x05\x06"); $cdoff = unpack('V', substr($b, $cd + 16, 4))[1];
$first = strpos($b, "PK\x01\x02");
$cases = [
  'ok' => $b,
  'cut' => substr($b, 0, 150),
  'cut-cd' => substr($b, 0, $cdoff + 20) . substr($b, $cd),
  'split' => substr_replace($b, "\x01\x00", $cd + 4, 2),
  'count' => substr_replace($b, "\x05\x00", $cd + 8, 2),
  'nomagic' => substr_replace($b, "PK\x09\x09", $first, 4),
  'encrypted' => substr_replace($b, "\x01\x00", $first + 8, 2),
  'zeroname' => substr_replace($b, "\x00\x00", $first + 28, 2),
  'method1' => substr_replace($b, "\x01\x00", $first + 10, 2),
  'method14' => substr_replace($b, "\x0e\x00", $first + 10, 2),
  'method99' => substr_replace($b, "\x63\x00", $first + 10, 2),
  'badlocal' => substr_replace($b, "\xff\xff\x00\x00", $first + 42, 4),
  'localname' => substr_replace($b, "\x07\x00", 26, 2),
  'trailing' => $b . 'junk',
  'comment-bad' => substr_replace($b, "\xff\x00", $cd + 20, 2),
  'empty-eocd' => "PK\x05\x06" . str_repeat("\0", 18),
];
foreach ($cases as $k => $data) {
  file_put_contents("$d/$k.zip", $data);
  echo "$k: ";
  try { $t = new PharData("$d/$k.zip"); echo "ok ", count($t), "\n"; unset($t); }
  catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }
}
echo "== through a url\n";
var_dump(@file_get_contents("phar://$d/cut.zip/a.txt"), rel(error_get_last()['message']));
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
ok: ok 2
cut: UnexpectedValueException: phar error: end of central directory not found in zip-based phar "D/cut.zip"
cut-cd: UnexpectedValueException: phar error: phar error: internal corruption (cannot read local file header) in zip-based phar "D/cut-cd.zip"
split: UnexpectedValueException: phar error: split archives spanning multiple zips cannot be processed in zip-based phar "D/split.zip"
count: UnexpectedValueException: phar error: corrupt zip archive, conflicting file count in end of central directory record in zip-based phar "D/count.zip"
nomagic: UnexpectedValueException: phar error: corrupted central directory entry, no magic signature in zip-based phar "D/nomagic.zip"
encrypted: UnexpectedValueException: phar error: Cannot process encrypted zip files in zip-based phar "D/encrypted.zip"
zeroname: UnexpectedValueException: phar error: Cannot process zips created from stdin (zero-length filename) in zip-based phar "D/zeroname.zip"
method1: UnexpectedValueException: phar error: unsupported compression method (Shrunk) used in this zip in zip-based phar "D/method1.zip"
method14: UnexpectedValueException: phar error: unsupported compression method (LZMA) used in this zip in zip-based phar "D/method14.zip"
method99: UnexpectedValueException: phar error: unsupported compression method (unknown) used in this zip in zip-based phar "D/method99.zip"
badlocal: UnexpectedValueException: phar error: phar error: internal corruption (cannot read local file header) in zip-based phar "D/badlocal.zip"
localname: UnexpectedValueException: phar error: phar error: internal corruption (local file header does not match central directory) in zip-based phar "D/localname.zip"
trailing: UnexpectedValueException: phar error: end of central directory not found in zip-based phar "D/trailing.zip"
comment-bad: UnexpectedValueException: phar error: end of central directory not found in zip-based phar "D/comment-bad.zip"
empty-eocd: UnexpectedValueException: internal corruption of phar "D/empty-eocd.zip" (__HALT_COMPILER(); not found)
== through a url
bool(false)
string(142) "file_get_contents(phar://D/cut.zip/a.txt): Failed to open stream: phar error: end of central directory not found in zip-based phar "D/cut.zip""
