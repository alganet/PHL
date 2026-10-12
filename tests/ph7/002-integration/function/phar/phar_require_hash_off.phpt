--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: phar.require_hash off lets an unsigned phar open
--DESCRIPTION--
With phar.require_hash off in the configuration, a phar-format archive whose
manifest declares no signature opens; with it on (php's default) the same
file is `phar "<path>" does not have a signature`.
--INI--
phar.readonly=0
phar.require_hash=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharnosig-' . getmypid();
@mkdir($d);
$p = new Phar("$d/src.phar");
$p->setStub('<?php __HALT_COMPILER(); ?>');
$p['a.txt'] = 'aa';
unset($p);
$b = file_get_contents("$d/src.phar");
$m = stripos($b, '__HALT_COMPILER();') + 23;
file_put_contents("$d/nosig.phar", substr_replace($b, pack('V', 0), $m + 10, 4));
$p = new Phar("$d/nosig.phar");
echo count($p), ' ', $p['a.txt']->getContent(), ' ', var_export($p->getSignature(), true), "\n";
unset($p);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
1 aa false
