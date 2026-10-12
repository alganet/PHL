--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive is executable by its contents, and each class takes only its own kind
--DESCRIPTION--
A tar or a zip is an executable archive only when it carries a
`.phar/stub.php`; the name only picks the route. A name whose extension says
tar or zip opens the archive as the class asked; any other name leaves it what
its contents are, and a Phar over a plain tar or zip is refused while the
archive stays open as data -- so the same name is then refused by Phar's name
screen and taken by PharData's. Re-opened as a Phar under another spelling of
its name while phar.readonly is on, a tar or zip without a stub is "not a phar
archive".
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharkind-' . getmypid();
@mkdir($d);
function t($label, $fn) {
    global $d;
    try {
        $r = $fn();
        echo "$label: ", get_class($r), ' ', count($r), "\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $e->getMessage()), '\\', '/'), "\n";
    }
}
$t = new PharData("$d/s.tar"); $t['a.txt'] = 'hi'; unset($t);
$z = new PharData("$d/s.zip"); $z['a.txt'] = 'hi'; unset($z);
$p = new Phar("$d/e.phar.tar"); $p['a.txt'] = 'hi'; unset($p);
$p = new Phar("$d/e.phar.zip"); $p['a.txt'] = 'hi'; unset($p);
copy("$d/s.tar", "$d/a.phar");
copy("$d/s.zip", "$d/b.phar");
copy("$d/s.tar", "$d/d.phar.tar");
copy("$d/e.phar.tar", "$d/c.tar");
copy("$d/e.phar.zip", "$d/c.zip");
copy("$d/s.tar", "$d/f.phar");
copy("$d/s.zip", "$d/g.phar");

t('Phar over a plain tar named .phar', fn() => new Phar("$d/a.phar"));
t('...then Phar', fn() => new Phar("$d/a.phar"));
t('...then PharData', fn() => new PharData("$d/a.phar"));
t('Phar over a plain zip named .phar', fn() => new Phar("$d/b.phar"));
t('...then PharData', fn() => new PharData("$d/b.phar"));
t('...then Phar', fn() => new Phar("$d/b.phar"));
t('PharData over a plain tar named .phar', fn() => new PharData("$d/f.phar"));
t('Phar over a plain tar named .phar.tar', fn() => new Phar("$d/d.phar.tar"));
t('PharData over an executable tar named .tar', fn() => new PharData("$d/c.tar"));
t('PharData over an executable zip named .zip', fn() => new PharData("$d/c.zip"));

t('Phar over a plain zip named .phar', fn() => new Phar("$d/g.phar"));
ini_set('phar.readonly', '1');
t('...then Phar, readonly', fn() => new Phar("$d/./g.phar"));

foreach (glob("$d/*") as $f) {
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
Phar over a plain tar named .phar: UnexpectedValueException: Phar class can only be used for executable tar and zip archives
...then Phar: UnexpectedValueException: Cannot create phar 'D/a.phar', file extension (or combination) not recognised or the directory does not exist
...then PharData: PharData 1
Phar over a plain zip named .phar: UnexpectedValueException: Phar class can only be used for executable tar and zip archives
...then PharData: PharData 1
...then Phar: UnexpectedValueException: Cannot create phar 'D/b.phar', file extension (or combination) not recognised or the directory does not exist
PharData over a plain tar named .phar: UnexpectedValueException: Cannot create phar 'D/f.phar', file extension (or combination) not recognised or the directory does not exist
Phar over a plain tar named .phar.tar: Phar 1
PharData over an executable tar named .tar: PharData 2
PharData over an executable zip named .zip: PharData 2
Phar over a plain zip named .phar: UnexpectedValueException: Phar class can only be used for executable tar and zip archives
...then Phar, readonly: UnexpectedValueException: 'D/./g.phar' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive
