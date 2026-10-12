--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive read only through a url reports its entries read-only
--DESCRIPTION--
php masks an entry's stat to read-only (0555) unless the archive was opened
for writing. A fresh run that only reads an archive through a url, or that
constructs a Phar under phar.readonly, sees every mode masked; a PharData
constructor opens its archive writeable whatever the directive says, and a
write-mode url door (here mkdir()) opens it writeable too.
--SKIPIF--
<?php
/* the permission bits pinned here are POSIX's */
if (PHP_OS_FAMILY === 'Windows') {
    die("skip POSIX permission bits\n");
}
?>
--INI--
phar.readonly=0
--FILE--
<?php
umask(022);
$d = sys_get_temp_dir() . '/phlt-pharpermro-' . getmypid();
@mkdir($d);
$p = new Phar("$d/a.phar");
$p['x.txt'] = 'x';
$p['x.txt']->chmod(0750);
$p->addEmptyDir('e');
unset($p);
$t = new PharData("$d/a.tar");
$t['x.txt'] = 'x';
$t['x.txt']->chmod(0750);
unset($t);
$php = PHP_BINARY;
$code = <<<'PHP'
$d = $argv[1];
if ($argv[2] === 'ctor') { $c = new Phar("$d/a.phar"); $t = new PharData("$d/a.tar"); }
if ($argv[2] === 'mkdir') { mkdir("phar://$d/a.phar/m"); }
foreach (['a.phar', 'a.tar'] as $a) {
    echo "  $a:";
    foreach (['x.txt', 'e', ''] as $n) {
        $s = @stat("phar://$d/$a/$n");
        echo ' ', ($n === '' ? '/' : $n), '=', $s ? sprintf('%o', $s['mode']) : 'no';
    }
    echo "\n";
}
PHP;
foreach (['url' => 0, 'ctor' => 0, 'ctor ' => 1, 'mkdir' => 0] as $how => $ro) {
    echo trim($how), " (phar.readonly=$ro):\n";
    passthru(escapeshellarg($php) . ' -d phar.readonly=' . $ro . ' -r ' . escapeshellarg($code) . ' ' . escapeshellarg($d) . ' ' . trim($how));
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
url (phar.readonly=0):
  a.phar: x.txt=100550 e=40555 /=40555
  a.tar: x.txt=100550 e=no /=40555
ctor (phar.readonly=0):
  a.phar: x.txt=100750 e=40777 /=40777
  a.tar: x.txt=100750 e=no /=40777
ctor (phar.readonly=1):
  a.phar: x.txt=100550 e=40555 /=40555
  a.tar: x.txt=100750 e=no /=40777
mkdir (phar.readonly=0):
  a.phar: x.txt=100750 e=40777 /=40777
  a.tar: x.txt=100550 e=no /=40555
