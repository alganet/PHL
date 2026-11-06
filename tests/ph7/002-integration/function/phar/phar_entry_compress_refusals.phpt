--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PharFileInfo::compress() refuses a tar member, a directory, an unknown method and a read-only phar; decompress() refuses a directory and a read-only phar
--EXTENSIONS--
phar
zlib
--INI--
phar.readonly=0
--FILE--
<?php
$d = __DIR__ . '/phar_entry_compress_refusals.d';
@mkdir($d);
function t($l, $f) { try { var_dump($f()); } catch (Throwable $e) { echo "$l: ", get_class($e), ': ', $e->getMessage(), "\n"; } }
$t = new PharData("$d/a.tar");
$t['f'] = 'x';
$t->addEmptyDir('dir');
t('tar gz', fn() => $t['f']->compress(Phar::GZ));
t('tar bz2', fn() => $t['f']->compress(Phar::BZ2));
t('tar odd', fn() => $t['f']->compress(7));
t('tar dir', fn() => $t['dir']->compress(Phar::GZ));
t('tar decompress', fn() => $t['f']->decompress());
t('tar dir decompress', fn() => $t['dir']->decompress());
$z = new PharData("$d/a.zip");
$z['f'] = str_repeat('x', 50);
$z->addEmptyDir('dir');
t('zip odd', fn() => $z['f']->compress(7));
t('zip none', fn() => $z['f']->compress(Phar::NONE));
t('zip dir', fn() => $z['dir']->compress(Phar::GZ));
t('zip gz', fn() => $z['f']->compress(Phar::GZ));
t('zip gz again', fn() => $z['f']->compress(Phar::GZ));
t('zip bz2 over gz', fn() => $z['f']->compress(Phar::BZ2));
t('zip state', fn() => [$z['f']->isCompressed(Phar::GZ), $z['f']->getContent()]);
t('zip decompress', fn() => $z['f']->decompress());
t('zip decompress again', fn() => $z['f']->decompress());
t('zip dir decompress', fn() => $z['dir']->decompress());
$x = new Phar("$d/x.phar.zip");
$x['f'] = str_repeat('y', 50);
$x['g'] = str_repeat('y', 50);
$x['g']->compress(Phar::GZ);
ini_set('phar.readonly', 1);
t('readonly compress', fn() => $x['f']->compress(Phar::GZ));
t('readonly decompress', fn() => $x['g']->decompress());
t('readonly decompress plain', fn() => $x['f']->decompress());
t('readonly data', fn() => $z['f']->compress(Phar::GZ));
unset($t, $z, $x);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
tar gz: BadMethodCallException: Cannot compress with Gzip compression, not possible with tar-based phar archives
tar bz2: BadMethodCallException: Cannot compress with Gzip compression, not possible with tar-based phar archives
tar odd: BadMethodCallException: Cannot compress with Gzip compression, not possible with tar-based phar archives
tar dir: BadMethodCallException: Cannot compress with Gzip compression, not possible with tar-based phar archives
bool(true)
tar dir decompress: BadMethodCallException: Phar entry is a directory, cannot set compression
zip odd: BadMethodCallException: Unknown compression type specified
zip none: BadMethodCallException: Unknown compression type specified
zip dir: BadMethodCallException: Phar entry is a directory, cannot set compression
bool(true)
bool(true)
zip bz2 over gz: BadMethodCallException: Cannot compress with bzip2 compression, bz2 extension is not enabled
array(2) {
  [0]=>
  bool(true)
  [1]=>
  string(50) "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
}
bool(true)
bool(true)
zip dir decompress: BadMethodCallException: Phar entry is a directory, cannot set compression
readonly compress: BadMethodCallException: Phar is readonly, cannot change compression
readonly decompress: BadMethodCallException: Phar is readonly, cannot decompress
bool(true)
bool(true)
