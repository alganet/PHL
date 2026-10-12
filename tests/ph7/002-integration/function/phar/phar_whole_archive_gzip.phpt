--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a gzip-compressed archive is read through its compression
--DESCRIPTION--
php takes a whole-archive gzip off before it picks a reader, so a `.tar.gz`
or `.tgz` opens as the tar it holds, reports Phar::GZ from isCompressed(),
and stays gzip when it is written back. A stream that will not inflate is
the zlib filter's `zlib: data error` notice and then `unable to decompress
gzipped phar archive "<path>" to temporary file`; bzip2 is php's refusal
for a build without its bz2 extension.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-phargz-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
$t = new PharData("$d/a.tar");
$t['x/y.txt'] = 'hello';
$t['z.txt'] = 'zz';
unset($t);
file_put_contents("$d/a.tar.gz", gzencode(file_get_contents("$d/a.tar")));
file_put_contents("$d/b.tgz", gzencode(file_get_contents("$d/a.tar")));
file_put_contents("$d/c.tar.bz2", "BZh91AY&SY" . str_repeat("\0", 40));
file_put_contents("$d/bad.tar.gz", "\x1f\x8b\x08" . str_repeat("\x01", 40));
foreach (['a.tar.gz', 'b.tgz', 'c.tar.bz2', 'bad.tar.gz'] as $n) {
    echo "$n: ";
    try {
        $p = new PharData("$d/$n");
        $l = [];
        foreach (new RecursiveIteratorIterator($p) as $k => $v) {
            $l[] = substr(strtr($k, '\\', '/'), strlen(strtr("phar://$d/$n/", '\\', '/'))) . '=' . file_get_contents($k);
        }
        echo implode(' ', $l), " compressed=", var_export($p->isCompressed(), true), "\n";
        unset($p);
    } catch (Throwable $e) {
        echo get_class($e), ": ", rel($e->getMessage()), "\n";
    }
}
var_dump(file_get_contents("phar://$d/a.tar.gz/x/y.txt"));
var_dump(file_get_contents("phar://$d/bad.tar.gz/x"));
$p = new PharData("$d/a.tar.gz");
$p['new.txt'] = 'N';
unset($p);
echo "written back: ", bin2hex(substr(file_get_contents("$d/a.tar.gz"), 0, 3)), "\n";
$p = new PharData("$d/a.tar.gz");
echo count($p), ' ', $p['new.txt']->getContent(), "\n";
unset($p);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
a.tar.gz: x/y.txt=hello z.txt=zz compressed=4096
b.tgz: x/y.txt=hello z.txt=zz compressed=4096
c.tar.bz2: UnexpectedValueException: unable to decompress bzipped phar archive "D/c.tar.bz2" to temporary file, enable bz2 extension in php.ini
bad.tar.gz:   [8] PharData::__construct(): zlib: data error
UnexpectedValueException: unable to decompress gzipped phar archive "D/bad.tar.gz" to temporary file
string(5) "hello"
  [8] file_get_contents(): zlib: data error
  [2] file_get_contents(phar://D/bad.tar.gz/x): Failed to open stream: unable to decompress gzipped phar archive "D/bad.tar.gz" to temporary file
bool(false)
written back: 1f8b08
3 N
