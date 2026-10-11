--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive nobody named answers its path as its alias
--DESCRIPTION--
php falls back to an archive's file name as its alias whenever none was given,
so getAlias() answers the path of every Phar, created or opened, and of every
PharData it opened from disk. Only a PharData created in this run has no alias
at all -- not even the one handed to its constructor. An alias handed to the
constructor of an archive that carries none names it for this run only: no
writer stores it, so the archive reopens under its path again.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharalias-' . getmypid();
@mkdir($d);
function rel($v) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', var_export($v, true));
}
function stored($f) {
    $b = file_get_contents($f);
    if (str_ends_with($f, '.phar')) {
        $m = strpos($b, "__HALT_COMPILER(); ?>\r\n") + 23;
        return 'manifest alias length ' . unpack('V', $b, $m + 14)[1];
    }
    return strpos($b, '.phar/alias.txt') === false ? 'no alias member' : 'an alias member';
}

echo "-- created\n";
foreach (['a.phar', 'b.phar.tar', 'c.phar.zip'] as $n) {
    $p = new Phar("$d/$n");
    echo "$n: ", rel($p->getAlias()), "\n";
    $p['x.txt'] = 'x';
    $p->setStub('<?php __HALT_COMPILER();');
    echo "  ", stored("$d/$n"), "\n";
}
$p = new Phar("$d/g.phar", 0, 'gal');
$p['x.txt'] = 'x';
echo "g.phar: ", rel($p->getAlias()), "\n";
foreach (['e.tar' => 'ale', 'f.zip' => null] as $n => $alias) {
    $p = new PharData("$d/$n", 0, $alias);
    echo "data $n: ", rel($p->getAlias()), "\n";
    $p['y.txt'] = 'y';
    echo "  ", rel($p->getAlias()), " ", stored("$d/$n"), "\n";
}
unset($p);

echo "-- reopened\n";
foreach (['a.phar', 'b.phar.tar', 'c.phar.zip', 'g.phar'] as $n) {
    $p = new Phar("$d/$n");
    echo "$n: ", rel($p->getAlias()), "\n";
}
foreach (['e.tar', 'f.zip'] as $n) {
    $p = new PharData("$d/$n");
    echo "data $n: ", rel($p->getAlias()), "\n";
}
unset($p);

echo "-- an alias for this run\n";
foreach (['a.phar', 'b.phar.tar', 'c.phar.zip'] as $n) {
    $copy = "$d/t-$n";
    copy("$d/$n", $copy);
    $p = new Phar($copy, 0, "t-$n");
    $p['z.txt'] = 'z';
    echo "t-$n: ", rel($p->getAlias()), " ", stored($copy), "\n";
}
copy("$d/f.zip", "$d/t-f.zip");
$p = new PharData("$d/t-f.zip", 0, 'tf');
$p['z.txt'] = 'z';
echo "data t-f.zip: ", rel($p->getAlias()), " ", stored("$d/t-f.zip"), "\n";
copy("$d/t-a.phar", "$d/u-a.phar");
$p = new Phar("$d/u-a.phar");
echo "u-a.phar: ", rel($p->getAlias()), "\n";
$p->setAlias('kept');
echo "  ", rel($p->getAlias()), " ", stored("$d/u-a.phar"), "\n";
unset($p);

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
-- created
a.phar: 'D/a.phar'
  manifest alias length 0
b.phar.tar: 'D/b.phar.tar'
  no alias member
c.phar.zip: 'D/c.phar.zip'
  no alias member
g.phar: 'gal'
data e.tar: NULL
  NULL no alias member
data f.zip: NULL
  NULL no alias member
-- reopened
a.phar: 'D/a.phar'
b.phar.tar: 'D/b.phar.tar'
c.phar.zip: 'D/c.phar.zip'
g.phar: 'gal'
data e.tar: NULL
data f.zip: NULL
-- an alias for this run
t-a.phar: 't-a.phar' manifest alias length 0
t-b.phar.tar: 't-b.phar.tar' no alias member
t-c.phar.zip: 't-c.phar.zip' no alias member
data t-f.zip: 'tf' no alias member
u-a.phar: 'D/u-a.phar'
  'kept' manifest alias length 4
