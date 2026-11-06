--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Overwriting a phar entry with a string gives it the default file bits again, not the ones chmod() set
--EXTENSIONS--
phar
--INI--
phar.readonly=0
--FILE--
<?php
$d = __DIR__ . '/phar_overwrite_resets_mode.d';
@mkdir($d);
umask(022);
$want = PHP_OS_FAMILY === 'Windows' ? 0666 : 0666 & ~umask();
foreach (['t.tar', 'z.zip'] as $name) {
    $p = new PharData("$d/$name");
    $p['a'] = str_repeat('x', 64);
    $p['a']->chmod(0600);
    $before = $p['a']->getPerms() & 0777;
    $p['a'] = 'y';
    $after = $p['a']->getPerms() & 0777;
    printf("%s: chmod gave %o, overwrite %s\n", $name, $before, $after === $want ? 'reset to the default bits' : sprintf('left %o', $after));
    unset($p);
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
t.tar: chmod gave 600, overwrite reset to the default bits
z.zip: chmod gave 600, overwrite reset to the default bits
