--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a new archive's format is what the extension the name screen settled on says
--DESCRIPTION--
php reads a new archive's format from the extension its name screen settled
on, not from a list of suffixes: the first `z` followed by `ip` says zip, else
the first `t` followed by `ar` says tar, case-sensitively and only past three
bytes. Any other extension is php's own format for a Phar and a tar for a
PharData -- so `new.txt`, `a.b` or `x.phartar` are data archives -- and a
PharData asked for Phar::ZIP becomes a zip only from a brand-new tar.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharfmt-' . getmypid();
@mkdir($d);
function kind($p) {
    $c = @file_get_contents($p);
    if ($c === false) return 'no file';
    if (str_starts_with($c, 'PK')) return 'zip';
    if (strlen($c) > 262 && substr($c, 257, 5) === 'ustar') return 'tar';
    return str_contains($c, '__HALT_COMPILER') ? 'phar' : 'other';
}
// Each case in its own directory: an archive stays known for the whole
// request after its file is gone, and re-creating it is no longer new.
function t($cls, $name, $fmt = null) {
    global $d;
    static $i = 0;
    $sub = "$d/" . $i++;
    mkdir($sub);
    if (strpos($name, '/')) mkdir("$sub/" . dirname($name));
    $p = "$sub/$name";
    echo $cls, ' ', $name, $fmt === null ? '' : " format=$fmt", ': ';
    try {
        $a = $fmt === null ? new $cls($p) : new $cls($p, 0, null, $fmt);
        $a['a.txt'] = 'A';
        unset($a);
        echo kind($p), "\n";
    } catch (Throwable $e) {
        echo get_class($e), ': ', strtr(str_replace([$sub, strtr($sub, '\\', '/')], 'D', $e->getMessage()), '\\', '/'), "\n";
    }
    @unlink($p);
    if (strpos($name, '/')) rmdir("$sub/" . dirname($name));
    rmdir($sub);
}
foreach (['new.txt', 'a.b', 'x.phartar', 'x.tz', 'x.tarzip', 'X.ZIP', 'x.tgz', 'd.phar.d/a.tar', 'x.phar', 'x.phar.tar'] as $n) {
    t('PharData', $n);
}
foreach (['new.txt', 'x.tgz', 'x.zip'] as $n) {
    t('PharData', $n, Phar::ZIP);
    t('PharData', $n, Phar::PHAR);
}
foreach (['x.zip.phar', 'x.tar.phar', 'x.phar.ztar', 'x.phar.tarzip', 'x.phar.ZIP', 'x.PHAR.zip'] as $n) {
    t('Phar', $n);
}
rmdir($d);
?>
--EXPECT--
PharData new.txt: tar
PharData a.b: tar
PharData x.phartar: tar
PharData x.tz: tar
PharData x.tarzip: zip
PharData X.ZIP: tar
PharData x.tgz: tar
PharData d.phar.d/a.tar: tar
PharData x.phar: UnexpectedValueException: Cannot create phar 'D/x.phar', file extension (or combination) not recognised or the directory does not exist
PharData x.phar.tar: UnexpectedValueException: Cannot create phar 'D/x.phar.tar', file extension (or combination) not recognised or the directory does not exist
PharData new.txt format=3: zip
PharData new.txt format=1: tar
PharData x.tgz format=3: zip
PharData x.tgz format=1: tar
PharData x.zip format=3: zip
PharData x.zip format=1: zip
Phar x.zip.phar: zip
Phar x.tar.phar: tar
Phar x.phar.ztar: tar
Phar x.phar.tarzip: zip
Phar x.phar.ZIP: phar
Phar x.PHAR.zip: UnexpectedValueException: Cannot create phar 'D/x.PHAR.zip', file extension (or combination) not recognised or the directory does not exist
