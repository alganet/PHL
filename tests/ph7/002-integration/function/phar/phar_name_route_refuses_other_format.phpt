--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a name that says tar or zip refuses an archive of any other format
--DESCRIPTION--
A constructor whose name's extension says tar or zip takes that route, and
the route accepts only its own format: an existing file of any other --
php's own format, or the other of the two -- is "already exists as a regular
phar", worded by the route. The refused archive stays open as the class's
kind, so a PharData asking again by the name finds php's own format open and
is told to use Phar; a Phar asking again for its own takes it; a zip under a
tar name is then taken as the zip it is. A read through the url still works.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharroute-' . getmypid();
@mkdir($d);
function t($label, $fn) {
    global $d;
    try {
        $r = $fn();
        echo "$label: ", is_object($r)
            ? get_class($r) . ' ' . count($r) . ' ' . ($r->isFileFormat(Phar::PHAR) ? 'phar' : ($r->isFileFormat(Phar::TAR) ? 'tar' : 'zip'))
            : var_export($r, true), "\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $e->getMessage()), '\\', '/'), "\n";
    }
}
$p = new Phar("$d/src.phar"); $p['a'] = 'A'; unset($p);
$t = new PharData("$d/src.tar"); $t['a'] = 'A'; unset($t);
$z = new PharData("$d/src.zip"); $z['a'] = 'A'; unset($z);
$copies = ['p1.tar' => 'src.phar', 'p2.zip' => 'src.phar', 'p3.phar.tar' => 'src.phar',
    'p4.phar.zip' => 'src.phar', 'p5.tar.gz' => 'src.phar', 'z1.tar' => 'src.zip', 't1.zip' => 'src.tar'];
foreach ($copies as $n => $s) {
    copy("$d/$s", "$d/$n");
}
t('PharData, phar format named .tar', fn() => new PharData("$d/p1.tar"));
t('...again', fn() => new PharData("$d/p1.tar"));
t('...as Phar', fn() => new Phar("$d/p1.tar"));
t('...read', fn() => file_get_contents("phar://$d/p1.tar/a"));
t('PharData, phar format named .zip', fn() => new PharData("$d/p2.zip"));
t('...again', fn() => new PharData("$d/p2.zip"));
t('Phar, phar format named .phar.tar', fn() => new Phar("$d/p3.phar.tar"));
t('...again', fn() => new Phar("$d/p3.phar.tar"));
t('Phar, phar format named .phar.zip', fn() => new Phar("$d/p4.phar.zip"));
t('...again', fn() => new Phar("$d/p4.phar.zip"));
t('PharData, phar format named .tar.gz', fn() => new PharData("$d/p5.tar.gz"));
t('PharData, a zip named .tar', fn() => new PharData("$d/z1.tar"));
t('...again', fn() => new PharData("$d/z1.tar"));
t('PharData, a tar named .zip', fn() => new PharData("$d/t1.zip"));

foreach (array_merge(['src.phar', 'src.tar', 'src.zip'], array_keys($copies)) as $n) {
    unlink("$d/$n");
}
rmdir($d);
?>
--EXPECT--
PharData, phar format named .tar: UnexpectedValueException: phar tar error: "D/p1.tar" already exists as a regular phar and must be deleted from disk prior to creating as a tar-based phar
...again: UnexpectedValueException: Cannot open 'D/p1.tar' as a PharData object. Use Phar::__construct() for executable archives
...as Phar: UnexpectedValueException: Cannot create phar 'D/p1.tar', file extension (or combination) not recognised or the directory does not exist
...read: 'A'
PharData, phar format named .zip: UnexpectedValueException: phar zip error: phar "D/p2.zip" already exists as a regular phar and must be deleted from disk prior to creating as a zip-based phar
...again: UnexpectedValueException: Cannot open 'D/p2.zip' as a PharData object. Use Phar::__construct() for executable archives
Phar, phar format named .phar.tar: UnexpectedValueException: phar tar error: "D/p3.phar.tar" already exists as a regular phar and must be deleted from disk prior to creating as a tar-based phar
...again: Phar 1 phar
Phar, phar format named .phar.zip: UnexpectedValueException: phar zip error: phar "D/p4.phar.zip" already exists as a regular phar and must be deleted from disk prior to creating as a zip-based phar
...again: Phar 1 phar
PharData, phar format named .tar.gz: UnexpectedValueException: phar tar error: "D/p5.tar.gz" already exists as a regular phar and must be deleted from disk prior to creating as a tar-based phar
PharData, a zip named .tar: UnexpectedValueException: phar tar error: "D/z1.tar" already exists as a regular phar and must be deleted from disk prior to creating as a tar-based phar
...again: PharData 1 zip
PharData, a tar named .zip: UnexpectedValueException: phar zip error: phar "D/t1.zip" already exists as a regular phar and must be deleted from disk prior to creating as a zip-based phar
