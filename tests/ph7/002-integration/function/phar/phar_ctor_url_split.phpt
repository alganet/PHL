--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a constructor given a phar:// url splits it with the name screen, then opens the archive part as a name
--DESCRIPTION--
php splits a constructor's phar:// url with its name screen: a first component
an archive is aliased by, or the path of an open archive of the class's kind,
settles the archive part, and otherwise the walk over the dots does, taking a
file or a name a new archive can go under. The constructor then runs on that
part as on a plain name -- so a new archive is created, an alias (no file) is
refused as a name, and each class's name rule applies -- and walks the rest.
Only a url the screen cannot split is "Cannot create a phar archive from a
URL like".
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharurl-' . getmypid();
@mkdir($d);
function m($s) {
    global $d;
    return strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $s), '\\', '/');
}
function t($cls, $url) {
    global $d;
    echo m("$cls $url"), ': ';
    try {
        $r = new $cls($url);
        echo get_class($r), ' ', count($r), "\n";
        foreach ($r as $k => $v) {
            echo '  ', m($k), "\n";
        }
    } catch (Throwable $e) {
        echo get_class($e), ': ', m($e->getMessage()), "\n";
    }
}
$p = new Phar("$d/e.phar"); $p['a'] = 'A'; $p['s/b'] = 'B'; unset($p);
$p = new Phar("$d/al.phar", 0, 'phlt-url-alias'); $p['a'] = 'A'; unset($p);
$t = new PharData("$d/t.tar"); $t['a'] = 'A'; $t['s/b'] = 'B'; unset($t);
$t = new PharData("$d/t2.tar"); $t['a'] = 'A'; unset($t);
copy("$d/t.tar", "$d/x.phar.tar");

t('Phar', "phar://$d/e.phar");
t('Phar', "phar://$d/e.phar/s");
t('Phar', "phar://$d/./e.phar/s/../s");
t('Phar', "phar://$d/e.phar/s/b");
t('PharData', "phar://$d/e.phar/");
t('PharData', "phar://$d/t.tar/s");
t('Phar', "phar://$d/t2.tar/");
t('PharData', "phar://$d/new.tar/");
t('Phar', "phar://$d/new.phar");
t('PharData', "phar://$d/new2.tar/sub");
t('Phar', "phar://phlt-url-alias/");
t('PharData', "phar://$d/x.phar.tar/");
t('Phar', "phar://$d/x.phar.tar/");
t('PharData', "phar://$d/nodir/z.tar/");

foreach (['e.phar', 'al.phar', 't.tar', 't2.tar', 'x.phar.tar'] as $n) {
    unlink("$d/$n");
}
rmdir($d);
?>
--EXPECT--
Phar phar://D/e.phar: Phar 2
  phar://D/e.phar/a
  phar://D/e.phar/s
Phar phar://D/e.phar/s: Phar 2
  phar://D/e.phar/s/b
Phar phar://D/./e.phar/s/../s: Phar 2
  phar://D/e.phar/s/b
Phar phar://D/e.phar/s/b: UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/e.phar/s/b): Failed to open directory: operation failed
PharData phar://D/e.phar/: UnexpectedValueException: Cannot create a phar archive from a URL like "phar://D/e.phar/". Phar objects can only be created from local files
PharData phar://D/t.tar/s: PharData 2
  phar://D/t.tar/s/b
Phar phar://D/t2.tar/: UnexpectedValueException: Cannot create a phar archive from a URL like "phar://D/t2.tar/". Phar objects can only be created from local files
PharData phar://D/new.tar/: PharData 0
Phar phar://D/new.phar: Phar 0
PharData phar://D/new2.tar/sub: UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/new2.tar/sub): Failed to open directory: operation failed
Phar phar://phlt-url-alias/: UnexpectedValueException: Cannot create phar 'phlt-url-alias', file extension (or combination) not recognised or the directory does not exist
PharData phar://D/x.phar.tar/: UnexpectedValueException: Cannot create phar 'D/x.phar.tar', file extension (or combination) not recognised or the directory does not exist
Phar phar://D/x.phar.tar/: Phar 2
  phar://D/x.phar.tar/a
  phar://D/x.phar.tar/s
PharData phar://D/nodir/z.tar/: UnexpectedValueException: Cannot create a phar archive from a URL like "phar://D/nodir/z.tar/". Phar objects can only be created from local files
