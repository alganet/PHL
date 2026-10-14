--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: converting an empty archive writes no file
--DESCRIPTION--
php's flush writes nothing for an archive with no entries and no stub of the
caller's, so converting an empty archive, to any format, leaves no file on
disk: the archive returned is an empty one, counting 0, and the first entry
written to it writes the file.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharempty-' . getmypid();
@mkdir($d);
$cases = [
    ['n1.tar', fn($s) => $s->convertToData(Phar::ZIP)],
    ['n2.tar', fn($s) => $s->convertToData(Phar::TAR, Phar::NONE, 'x.tar')],
    ['n3.zip', fn($s) => $s->convertToData(Phar::TAR)],
    ['n4.tar', fn($s) => $s->convertToExecutable(Phar::PHAR)],
    ['n5.tar', fn($s) => $s->convertToExecutable(Phar::TAR)],
    ['n6.tar', fn($s) => $s->convertToExecutable(Phar::ZIP)],
    ['n7.phar', fn($s) => $s->convertToExecutable(Phar::TAR)],
];
foreach ($cases as [$n, $f]) {
    $s = str_contains($n, 'phar') ? new Phar("$d/$n") : new PharData("$d/$n");
    $r = $f($s);
    echo $n, ' -> ', basename($r->getPath()), ' ', get_class($r), ' count=', count($r),
        ' on disk=', var_export(file_exists($r->getPath()), true), "\n";
}
$r = (new PharData("$d/w.tar"))->convertToData(Phar::ZIP);
$r['a'] = 'A';
echo 'after a write: ', basename($r->getPath()), ' count=', count($r), ' on disk=', var_export(file_exists($r->getPath()), true), "\n";
unset($r, $s);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
n1.tar -> n1.zip PharData count=0 on disk=false
n2.tar -> n2.x.tar PharData count=0 on disk=false
n3.zip -> n3.tar PharData count=0 on disk=false
n4.tar -> n4.phar Phar count=0 on disk=false
n5.tar -> n5.phar.tar Phar count=0 on disk=false
n6.tar -> n6.phar.zip Phar count=0 on disk=false
n7.phar -> n7.phar.tar Phar count=0 on disk=false
after a write: w.zip count=1 on disk=true
