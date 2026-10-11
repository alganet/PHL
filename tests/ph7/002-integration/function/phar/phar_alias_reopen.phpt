--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an alias handed to an open meets the one the archive already has
--DESCRIPTION--
An archive that stores an alias keeps it. Read afresh, a plain phar refuses a
constructor's different alias with `cannot load phar ... with implicit alias`
and is not opened at all, while a tar or a zip keeps its own without a word.
Once an archive is open with an alias of its own -- stored, or named when it
was created -- every later open under another one is refused: `alias ... is
already used for archive`. An alias that is only temporary (the file stores
none) is never refused: a later open files the archive under the new name,
which its urls then go by, yet getAlias() keeps answering the first.
Phar::loadPhar() follows the same rules and throws PharException.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharreopen-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
function t($label, $f) {
    try {
        $r = var_export($f(), true);
    } catch (Throwable $e) {
        $r = get_class($e) . ': ' . $e->getMessage();
    }
    echo "$label: ", rel($r), "\n";
}

foreach (['phar', 'phar.tar', 'phar.zip'] as $ext) {
    $p = new Phar("$d/m.$ext", 0, "own-$ext");
    $p['x.txt'] = 'x';
    $p = new Phar("$d/s.$ext", 0, "st-$ext");
    $p['x.txt'] = 'x';
    $p = new Phar("$d/n.$ext");
    $p['x.txt'] = 'x';
    unset($p);
    copy("$d/s.$ext", "$d/f1.$ext");
    copy("$d/n.$ext", "$d/f2.$ext");
}

echo "-- read afresh under another alias\n";
foreach (['phar', 'phar.tar', 'phar.zip'] as $ext) {
    t("f1.$ext as other-$ext", fn() => (new Phar("$d/f1.$ext", 0, "other-$ext"))->getAlias());
    t("f1.$ext", fn() => (new Phar("$d/f1.$ext"))->getAlias());
}

echo "-- open with an alias of its own\n";
foreach (['phar', 'phar.tar', 'phar.zip'] as $ext) {
    t("f1.$ext as again-$ext", fn() => (new Phar("$d/f1.$ext", 0, "again-$ext"))->getAlias());
    t("m.$ext as own-$ext", fn() => (new Phar("$d/m.$ext", 0, "own-$ext"))->getAlias());
    t("m.$ext as new-$ext", fn() => (new Phar("$d/m.$ext", 0, "new-$ext"))->getAlias());
}

echo "-- a temporary alias moves\n";
foreach (['phar', 'phar.tar', 'phar.zip'] as $ext) {
    t("f2.$ext as first-$ext", fn() => (new Phar("$d/f2.$ext", 0, "first-$ext"))->getAlias());
    t("f2.$ext as second-$ext", fn() => (new Phar("$d/f2.$ext", 0, "second-$ext"))->getAlias());
    t("  phar://first-$ext", fn() => @file_get_contents("phar://first-$ext/x.txt"));
    t("  phar://second-$ext", fn() => @file_get_contents("phar://second-$ext/x.txt"));
    t("n.$ext as path-$ext", fn() => (new Phar("$d/n.$ext", 0, "path-$ext"))->getAlias());
    t("  phar://path-$ext", fn() => @file_get_contents("phar://path-$ext/x.txt"));
}

echo "-- loadPhar\n";
$p = new Phar("$d/s3.phar", 0, 'l-own');
$p['x.txt'] = 'x';
unset($p);
copy("$d/s3.phar", "$d/f3.phar");
t("f3.phar as lother", fn() => Phar::loadPhar("$d/f3.phar", 'lother'));
t("f3.phar", fn() => Phar::loadPhar("$d/f3.phar"));
t("f3.phar as lother", fn() => Phar::loadPhar("$d/f3.phar", 'lother'));
t("f3.phar as l-own", fn() => Phar::loadPhar("$d/f3.phar", 'l-own'));

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
-- read afresh under another alias
f1.phar as other-phar: UnexpectedValueException: cannot load phar "D/f1.phar" with implicit alias "st-phar" under different alias "other-phar"
f1.phar: 'st-phar'
f1.phar.tar as other-phar.tar: 'st-phar.tar'
f1.phar.tar: 'st-phar.tar'
f1.phar.zip as other-phar.zip: 'st-phar.zip'
f1.phar.zip: 'st-phar.zip'
-- open with an alias of its own
f1.phar as again-phar: UnexpectedValueException: alias "again-phar" is already used for archive "D/f1.phar" cannot be overloaded with "D/f1.phar"
m.phar as own-phar: 'own-phar'
m.phar as new-phar: UnexpectedValueException: alias "new-phar" is already used for archive "D/m.phar" cannot be overloaded with "D/m.phar"
f1.phar.tar as again-phar.tar: UnexpectedValueException: alias "again-phar.tar" is already used for archive "D/f1.phar.tar" cannot be overloaded with "D/f1.phar.tar"
m.phar.tar as own-phar.tar: 'own-phar.tar'
m.phar.tar as new-phar.tar: UnexpectedValueException: alias "new-phar.tar" is already used for archive "D/m.phar.tar" cannot be overloaded with "D/m.phar.tar"
f1.phar.zip as again-phar.zip: UnexpectedValueException: alias "again-phar.zip" is already used for archive "D/f1.phar.zip" cannot be overloaded with "D/f1.phar.zip"
m.phar.zip as own-phar.zip: 'own-phar.zip'
m.phar.zip as new-phar.zip: UnexpectedValueException: alias "new-phar.zip" is already used for archive "D/m.phar.zip" cannot be overloaded with "D/m.phar.zip"
-- a temporary alias moves
f2.phar as first-phar: 'first-phar'
f2.phar as second-phar: 'first-phar'
  phar://first-phar: false
  phar://second-phar: 'x'
n.phar as path-phar: 'D/n.phar'
  phar://path-phar: 'x'
f2.phar.tar as first-phar.tar: 'first-phar.tar'
f2.phar.tar as second-phar.tar: 'first-phar.tar'
  phar://first-phar.tar: false
  phar://second-phar.tar: 'x'
n.phar.tar as path-phar.tar: 'D/n.phar.tar'
  phar://path-phar.tar: 'x'
f2.phar.zip as first-phar.zip: 'first-phar.zip'
f2.phar.zip as second-phar.zip: 'first-phar.zip'
  phar://first-phar.zip: false
  phar://second-phar.zip: 'x'
n.phar.zip as path-phar.zip: 'D/n.phar.zip'
  phar://path-phar.zip: 'x'
-- loadPhar
f3.phar as lother: PharException: cannot load phar "D/f3.phar" with implicit alias "l-own" under different alias "lother"
f3.phar: true
f3.phar as lother: PharException: alias "lother" is already used for archive "D/f3.phar" cannot be overloaded with "D/f3.phar"
f3.phar as l-own: true
