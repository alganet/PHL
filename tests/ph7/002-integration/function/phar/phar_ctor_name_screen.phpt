--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: both constructors screen the archive's NAME before the file
--DESCRIPTION--
php tests the name an archive is constructed under before it reads the file,
as an existing archive and then as a new one, for Phar and PharData alike.
The test walks every dot of the whole path, each opening a candidate
extension up to the next `/`: a Phar needs a `.phar` that ends the candidate
or is followed by `.` or `/`, a PharData may have anything BUT that, and a
candidate that names a directory never passes. So a PharData refuses an
existing `.phar`, `.phar.tar` or `.phar.zip` file whatever it holds, and
both refuse a name with no extension at all or one that starts with a dot.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharname-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
$t = new PharData("$d/src.tar"); $t['x'] = 'y'; unset($t);
$z = new PharData("$d/src.zip"); $z['x'] = 'y'; unset($z);
$p = new Phar("$d/src.phar.tar"); $p['x'] = 'y'; unset($p);
$names = ['x.txt', 'noext', 'x.tgz', 'X.TAR', 'x.tar.bak', 'x.zipx', 'x.phar.bak', 'x.PHAR.tar', '.tar', 'x.phar',
          'e.phar.tar', 'e.phar.zip', 'e.tar.phar'];
foreach ($names as $n) {
    copy(str_contains($n, 'zip') ? "$d/src.zip" : (str_contains($n, 'phar.tar') ? "$d/src.phar.tar" : "$d/src.tar"), "$d/$n");
}
foreach (array_merge($names, ['new.txt.tar', 'new.phar.bak', 'nodir/new.tar', 'nodir/new.phar']) as $n) {
    foreach (['PharData', 'Phar'] as $c) {
        if (($c === 'Phar' && in_array($n, ['e.tar.phar', 'x.phar', 'x.phar.bak'])) || ($c === 'PharData' && $n === 'x.txt')) {
            continue;
        }
        echo "$c $n: ";
        try { $o = new $c("$d/$n"); echo "ok\n"; unset($o); }
        catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }
    }
}
foreach (scandir($d) as $f) {
    if ($f !== '.' && $f !== '..') unlink("$d/$f");
}
rmdir($d);
?>
--EXPECT--
Phar x.txt: UnexpectedValueException: Cannot create phar 'D/x.txt', file extension (or combination) not recognised or the directory does not exist
PharData noext: UnexpectedValueException: Cannot create phar 'D/noext', file extension (or combination) not recognised or the directory does not exist
Phar noext: UnexpectedValueException: Cannot create phar 'D/noext', file extension (or combination) not recognised or the directory does not exist
PharData x.tgz: ok
Phar x.tgz: UnexpectedValueException: Cannot create phar 'D/x.tgz', file extension (or combination) not recognised or the directory does not exist
PharData X.TAR: ok
Phar X.TAR: UnexpectedValueException: Cannot create phar 'D/X.TAR', file extension (or combination) not recognised or the directory does not exist
PharData x.tar.bak: ok
Phar x.tar.bak: UnexpectedValueException: Cannot create phar 'D/x.tar.bak', file extension (or combination) not recognised or the directory does not exist
PharData x.zipx: ok
Phar x.zipx: UnexpectedValueException: Cannot create phar 'D/x.zipx', file extension (or combination) not recognised or the directory does not exist
PharData x.phar.bak: UnexpectedValueException: Cannot create phar 'D/x.phar.bak', file extension (or combination) not recognised or the directory does not exist
PharData x.PHAR.tar: ok
Phar x.PHAR.tar: UnexpectedValueException: Cannot create phar 'D/x.PHAR.tar', file extension (or combination) not recognised or the directory does not exist
PharData .tar: UnexpectedValueException: Cannot create phar 'D/.tar', file extension (or combination) not recognised or the directory does not exist
Phar .tar: UnexpectedValueException: Cannot create phar 'D/.tar', file extension (or combination) not recognised or the directory does not exist
PharData x.phar: UnexpectedValueException: Cannot create phar 'D/x.phar', file extension (or combination) not recognised or the directory does not exist
PharData e.phar.tar: UnexpectedValueException: Cannot create phar 'D/e.phar.tar', file extension (or combination) not recognised or the directory does not exist
Phar e.phar.tar: ok
PharData e.phar.zip: UnexpectedValueException: Cannot create phar 'D/e.phar.zip', file extension (or combination) not recognised or the directory does not exist
Phar e.phar.zip: ok
PharData e.tar.phar: UnexpectedValueException: Cannot create phar 'D/e.tar.phar', file extension (or combination) not recognised or the directory does not exist
PharData new.txt.tar: ok
Phar new.txt.tar: UnexpectedValueException: Cannot create phar 'D/new.txt.tar', file extension (or combination) not recognised or the directory does not exist
PharData new.phar.bak: UnexpectedValueException: Cannot create phar 'D/new.phar.bak', file extension (or combination) not recognised or the directory does not exist
Phar new.phar.bak: ok
PharData nodir/new.tar: UnexpectedValueException: Cannot create phar 'D/nodir/new.tar', file extension (or combination) not recognised or the directory does not exist
Phar nodir/new.tar: UnexpectedValueException: Cannot create phar 'D/nodir/new.tar', file extension (or combination) not recognised or the directory does not exist
PharData nodir/new.phar: UnexpectedValueException: Cannot create phar 'D/nodir/new.phar', file extension (or combination) not recognised or the directory does not exist
Phar nodir/new.phar: UnexpectedValueException: Cannot create phar 'D/nodir/new.phar', file extension (or combination) not recognised or the directory does not exist
