--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: convertToExecutable(), convertToData(), compress() and decompress()
--DESCRIPTION--
Each writes a NEW archive beside the source -- the source's name with the
longest of php's archive extensions it ends with (else its last one) replaced
by the one asked for, or by the format's default -- holding every entry and
the metadata, and opens it by that name as a Phar or a PharData. Refused in
php's words: an unknown format or compression, php's own format as data,
whole-archive compression of a zip, a name already open or already on disk,
an extension the class's name screen will not take, and, under phar.readonly,
any executable result. Each result is checked by its entries.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharconv-' . getmypid();
@mkdir($d);
function m($s) {
    global $d;
    return strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $s), '\\', '/');
}
function show($o) {
    if (!is_object($o)) return var_export($o, true);
    $f = $o->isFileFormat(Phar::PHAR) ? 'phar' : ($o->isFileFormat(Phar::TAR) ? 'tar' : 'zip');
    $e = [];
    foreach (new RecursiveIteratorIterator($o) as $k => $v) {
        $e[] = substr(strtr($k, '\\', '/'), strlen(strtr('phar://' . $o->getPath(), '\\', '/')) + 1) . '=' . file_get_contents($k);
    }
    sort($e);
    return get_class($o) . ' ' . m($o->getPath()) . " $f compressed=" . var_export($o->isCompressed(), true)
        . ' [' . implode(',', $e) . '] alias=' . m(var_export($o->getAlias(), true));
}
function t($label, $fn) {
    try {
        $r = show($fn());
        echo "$label: $r\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', m($e->getMessage()), "\n";
    }
}
function fresh($name, $cls = 'Phar') {
    global $d;
    $o = new $cls("$d/$name");
    $o['a'] = 'A';
    $o['s/b'] = 'B';
    return $o;
}
$p = fresh('e.phar');
t('convertToData()', fn() => $p->convertToData());
t('convertToData(TAR)', fn() => $p->convertToData(Phar::TAR));
t('convertToData(ZIP)', fn() => $p->convertToData(Phar::ZIP));
t('convertToData(TAR) again', fn() => $p->convertToData(Phar::TAR));
t('convertToData(TAR, GZ)', fn() => $p->convertToData(Phar::TAR, Phar::GZ));
t('convertToData(ZIP, GZ)', fn() => $p->convertToData(Phar::ZIP, Phar::GZ));
t('convertToData(TAR, NONE, "x.tar")', fn() => $p->convertToData(Phar::TAR, Phar::NONE, 'x.tar'));
t('convertToData(TAR, NONE, ".foo")', fn() => $p->convertToData(Phar::TAR, Phar::NONE, '.foo'));
t('convertToData(TAR, NONE, "phar.tar")', fn() => $p->convertToData(Phar::TAR, Phar::NONE, 'phar.tar'));
t('convertToData(PHAR)', fn() => $p->convertToData(Phar::PHAR));
t('convertToData(99)', fn() => $p->convertToData(99));
t('convertToData(TAR, 99)', fn() => $p->convertToData(Phar::TAR, 99));
t('convertToExecutable(TAR)', fn() => $p->convertToExecutable(Phar::TAR));
t('convertToExecutable(ZIP)', fn() => $p->convertToExecutable(Phar::ZIP));
t('convertToExecutable()', fn() => $p->convertToExecutable());
t('convertToExecutable(PHAR, GZ)', fn() => $p->convertToExecutable(Phar::PHAR, Phar::GZ));
t('convertToExecutable(99)', fn() => $p->convertToExecutable(99));
t('convertToExecutable(TAR, NONE, "tar")', fn() => $p->convertToExecutable(Phar::TAR, Phar::NONE, 'tar'));
t('compress(GZ), the file written above', fn() => $p->compress(Phar::GZ));
t('compress(NONE, "y.phar")', fn() => $p->compress(Phar::NONE, 'y.phar'));
t('compress(77)', fn() => $p->compress(77));
t('decompress()', fn() => $p->decompress());
$g = fresh('g.phar');
$gz = $g->compress(Phar::GZ);
t('gz decompress()', fn() => $gz->decompress());
t('gz decompress("z.phar")', fn() => $gz->decompress('z.phar'));
$t = fresh('t.tar', 'PharData');
t('tar compress(GZ)', fn() => $t->compress(Phar::GZ));
t('tar convertToData(ZIP)', fn() => $t->convertToData(Phar::ZIP));
t('tar convertToExecutable()', fn() => $t->convertToExecutable());
t('tar convertToExecutable(PHAR)', fn() => $t->convertToExecutable(Phar::PHAR));
$z = fresh('z.zip', 'PharData');
t('zip compress(GZ)', fn() => $z->compress(Phar::GZ));
t('zip decompress()', fn() => $z->decompress());
t('zip convertToData(TAR)', fn() => $z->convertToData(Phar::TAR));
t('zip convertToExecutable(ZIP)', fn() => $z->convertToExecutable(Phar::ZIP));
$al = new Phar("$d/al.phar", 0, 'phlt-conv-alias');
$al['a'] = 'A';
t('aliased convertToData(TAR)', fn() => $al->convertToData(Phar::TAR));
t('aliased convertToExecutable(TAR)', fn() => $al->convertToExecutable(Phar::TAR));
ini_set('phar.readonly', '1');
t('readonly convertToExecutable(ZIP)', fn() => $p->convertToExecutable(Phar::ZIP));
t('readonly compress(GZ)', fn() => $p->compress(Phar::GZ));
t('readonly decompress()', fn() => $p->decompress());
t('readonly convertToData(ZIP, NONE, "r.zip")', fn() => $p->convertToData(Phar::ZIP, Phar::NONE, 'r.zip'));
t('readonly tar compress(GZ, "r.tar.gz")', fn() => $t->compress(Phar::GZ, 'r.tar.gz'));

unset($p, $g, $gz, $t, $z, $al);
foreach (glob("$d/*") as $f) {
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
convertToData(): UnexpectedValueException: Cannot write out data phar archive, use Phar::TAR or Phar::ZIP
convertToData(TAR): PharData D/e.tar tar compressed=false [a=A,s/b=B] alias=NULL
convertToData(ZIP): PharData D/e.zip zip compressed=false [a=A,s/b=B] alias=NULL
convertToData(TAR) again: BadMethodCallException: Unable to add newly converted phar "D/e.tar" to the list of phars, a phar with that name already exists
convertToData(TAR, GZ): PharData D/e.tar.gz tar compressed=4096 [a=A,s/b=B] alias=NULL
convertToData(ZIP, GZ): BadMethodCallException: Cannot compress entire archive with gzip, zip archives do not support whole-archive compression
convertToData(TAR, NONE, "x.tar"): PharData D/e.x.tar tar compressed=false [a=A,s/b=B] alias=NULL
convertToData(TAR, NONE, ".foo"): PharData D/e.foo tar compressed=false [a=A,s/b=B] alias=NULL
convertToData(TAR, NONE, "phar.tar"): BadMethodCallException: data phar "D/e.phar.tar" has invalid extension phar.tar
convertToData(PHAR): UnexpectedValueException: Cannot write out data phar archive, use Phar::TAR or Phar::ZIP
convertToData(99): BadMethodCallException: Unknown file format specified, please pass one of Phar::TAR or Phar::ZIP
convertToData(TAR, 99): BadMethodCallException: Unknown compression specified, please pass one of Phar::GZ or Phar::BZ2
convertToExecutable(TAR): Phar D/e.phar.tar tar compressed=false [a=A,s/b=B] alias=NULL
convertToExecutable(ZIP): Phar D/e.phar.zip zip compressed=false [a=A,s/b=B] alias=NULL
convertToExecutable(): BadMethodCallException: Unable to add newly converted phar "D/e.phar" to the list of phars, a phar with that name already exists
convertToExecutable(PHAR, GZ): Phar D/e.phar.gz phar compressed=4096 [a=A,s/b=B] alias=NULL
convertToExecutable(99): BadMethodCallException: Unknown file format specified, please pass one of Phar::PHAR, Phar::TAR or Phar::ZIP
convertToExecutable(TAR, NONE, "tar"): BadMethodCallException: Unable to add newly converted phar "D/e.tar" to the list of phars, a phar with that name already exists
compress(GZ), the file written above: BadMethodCallException: phar "D/e.phar.gz" exists and must be unlinked prior to conversion
compress(NONE, "y.phar"): Phar D/e.y.phar phar compressed=false [a=A,s/b=B] alias=NULL
compress(77): BadMethodCallException: Unknown compression specified, please pass one of Phar::GZ or Phar::BZ2
decompress(): BadMethodCallException: Unable to add newly converted phar "D/e.phar" to the list of phars, a phar with that name already exists
gz decompress(): BadMethodCallException: Unable to add newly converted phar "D/g.phar" to the list of phars, a phar with that name already exists
gz decompress("z.phar"): Phar D/g.z.phar phar compressed=false [a=A,s/b=B] alias=NULL
tar compress(GZ): PharData D/t.tar.gz tar compressed=4096 [a=A,s/b=B] alias=NULL
tar convertToData(ZIP): PharData D/t.zip zip compressed=false [a=A,s/b=B] alias=NULL
tar convertToExecutable(): Phar D/t.phar.tar tar compressed=false [a=A,s/b=B] alias=NULL
tar convertToExecutable(PHAR): Phar D/t.phar phar compressed=false [a=A,s/b=B] alias=NULL
zip compress(GZ): UnexpectedValueException: Cannot compress zip-based archives with whole-archive compression
zip decompress(): UnexpectedValueException: Cannot decompress zip-based archives with whole-archive compression
zip convertToData(TAR): PharData D/z.tar tar compressed=false [a=A,s/b=B] alias=NULL
zip convertToExecutable(ZIP): Phar D/z.phar.zip zip compressed=false [a=A,s/b=B] alias=NULL
aliased convertToData(TAR): PharData D/al.tar tar compressed=false [a=A] alias=NULL
aliased convertToExecutable(TAR): Phar D/al.phar.tar tar compressed=false [a=A] alias='D/al.phar.tar'
readonly convertToExecutable(ZIP): UnexpectedValueException: Cannot write out executable phar archive, phar is read-only
readonly compress(GZ): UnexpectedValueException: Cannot compress phar archive, phar is read-only
readonly decompress(): UnexpectedValueException: Cannot decompress phar archive, phar is read-only
readonly convertToData(ZIP, NONE, "r.zip"): PharData D/e.r.zip zip compressed=false [a=A,s/b=B] alias=NULL
readonly tar compress(GZ, "r.tar.gz"): PharData D/t.r.tar.gz tar compressed=4096 [a=A,s/b=B] alias=NULL
