--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: under phar.readonly, an open tar or zip without a stub is no phar to a url naming `.phar`
--DESCRIPTION--
php's phar:// read door asks its table of open archives for the kind the
NAME decides: a host with `.phar` anywhere in it wants an executable
archive. While phar.readonly is on, an open tar or zip with no
`.phar/stub.php` is then "not a phar archive", whichever class opened it.
The read that first takes the archive off disk was not on that table yet and
succeeds; every later door -- a read, a stat, a directory, PharFileInfo, and
the directory walk a Phar or PharData constructor hands its own url -- is
refused. A name without `.phar`, or an archive with a stub, is never asked.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharread-' . getmypid();
@mkdir($d);
@mkdir("$d/d.phar.d");
function m($s) {
    global $d;
    return strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $s), '\\', '/');
}
function t($label, $fn) {
    error_clear_last();
    try {
        $r = $fn();
        echo "$label: ", is_object($r) ? get_class($r) . ' ' . count($r) : var_export($r, true), "\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', m($e->getMessage()), "\n";
    }
    $g = error_get_last();
    if ($g) echo '  ', m($g['message']), "\n";
}
$t = new PharData("$d/s.tar"); $t['a'] = 'A'; $t['s/b'] = 'B'; unset($t);
$z = new PharData("$d/s.zip"); $z['a'] = 'A'; unset($z);
$p = new Phar("$d/e.phar.tar"); $p['a'] = 'A'; $p->setStub('<?php __HALT_COMPILER();'); unset($p);
foreach (['x.phartar', 'd.phar.d/a.tar', 'g.phar.tar', 'c.phartar'] as $n) {
    copy("$d/s.tar", "$d/$n");
}
copy("$d/s.zip", "$d/y.pharzip");
ini_set('phar.readonly', '1');

t('first read', fn() => @file_get_contents("phar://$d/x.phartar/a"));
t('second read', fn() => @file_get_contents("phar://$d/x.phartar/a"));
t('file_exists', fn() => file_exists("phar://$d/x.phartar/s/b"));
t('is_dir', fn() => is_dir("phar://$d/x.phartar/s"));
t('opendir', fn() => @opendir("phar://$d/x.phartar/s"));
t('PharFileInfo', fn() => new PharFileInfo("phar://$d/x.phartar/a"));
t('PharData', fn() => new PharData("$d/x.phartar"));
t('zip first read', fn() => @file_get_contents("phar://$d/y.pharzip/a"));
t('zip second read', fn() => @file_get_contents("phar://$d/y.pharzip/a"));
t('PharData, .phar in a directory', fn() => new PharData("$d/d.phar.d/a.tar"));
t('...then a read', fn() => @file_get_contents("phar://$d/d.phar.d/a.tar/a"));
t('PharData url form', fn() => new PharData("phar://$d/c.phartar/s"));
t('Phar over a stubless .phar.tar', fn() => new Phar("$d/g.phar.tar"));
t('...again', fn() => new Phar("$d/g.phar.tar"));
t('with a stub', fn() => file_get_contents("phar://$d/e.phar.tar/a") . file_get_contents("phar://$d/e.phar.tar/a"));
t('no .phar in the name', fn() => file_get_contents("phar://$d/s.tar/a") . file_get_contents("phar://$d/s.tar/a"));

foreach (['s.tar', 's.zip', 'e.phar.tar', 'x.phartar', 'd.phar.d/a.tar', 'g.phar.tar', 'c.phartar', 'y.pharzip'] as $n) {
    unlink("$d/$n");
}
rmdir("$d/d.phar.d");
rmdir($d);
?>
--EXPECT--
first read: 'A'
second read: false
  file_get_contents(phar://D/x.phartar/a): Failed to open stream: 'D/x.phartar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
file_exists: false
is_dir: false
opendir: false
  opendir(phar://D/x.phartar/s): Failed to open directory: 'D/x.phartar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
phar url "phar://D/x.phartar/s" is unknown
PharFileInfo: RuntimeException: Cannot open phar file 'phar://D/x.phartar/a': 'D/x.phartar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
PharData: UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/x.phartar/): Failed to open directory: 'D/x.phartar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
phar url "phar://D/x.phartar/" is unknown
zip first read: 'A'
zip second read: false
  file_get_contents(phar://D/y.pharzip/a): Failed to open stream: 'D/y.pharzip' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
PharData, .phar in a directory: UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/d.phar.d/a.tar/): Failed to open directory: 'D/d.phar.d/a.tar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
phar url "phar://D/d.phar.d/a.tar/" is unknown
...then a read: false
  file_get_contents(phar://D/d.phar.d/a.tar/a): Failed to open stream: 'D/d.phar.d/a.tar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
PharData url form: UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/c.phartar/s): Failed to open directory: 'D/c.phartar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
phar url "phar://D/c.phartar/s" is unknown
Phar over a stubless .phar.tar: UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/g.phar.tar/): Failed to open directory: 'D/g.phar.tar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
phar url "phar://D/g.phar.tar/" is unknown
...again: UnexpectedValueException: 'D/g.phar.tar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
with a stub: 'AA'
no .phar in the name: 'AA'
