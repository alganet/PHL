--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive made in this run reports php's own api version
--DESCRIPTION--
php keeps its own api version, 1.1.1, on an archive it creates, whatever the
format -- a PharData's tar and zip included -- and it stays on that archive
for the rest of the run. Only the manifest it writes says 1.1.0, so a phar
read back off disk answers that, and a tar or zip read off disk answers ''.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharver-' . getmypid();
@mkdir($d);
foreach (['Phar' => ['a.phar', 'b.phar.tar', 'c.phar.zip'], 'PharData' => ['d.tar', 'e.zip']] as $class => $names) {
    foreach ($names as $n) {
        $o = new $class("$d/$n");
        echo "$n new: ", var_export($o->getVersion(), true);
        $o['x'] = 'y';
        echo ", written: ", var_export($o->getVersion(), true);
        unset($o);
        $o = new $class("$d/$n");
        echo ", reopened: ", var_export($o->getVersion(), true), "\n";
        unset($o);
    }
}
file_put_contents("phar://$d/f.phar/x", 'y');
echo "url-made: ", (new Phar("$d/f.phar"))->getVersion(), "\n";
echo "api: ", Phar::apiVersion(), "\n";
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
a.phar new: '1.1.1', written: '1.1.1', reopened: '1.1.1'
b.phar.tar new: '1.1.1', written: '1.1.1', reopened: '1.1.1'
c.phar.zip new: '1.1.1', written: '1.1.1', reopened: '1.1.1'
d.tar new: '1.1.1', written: '1.1.1', reopened: '1.1.1'
e.zip new: '1.1.1', written: '1.1.1', reopened: '1.1.1'
url-made: 1.1.1
api: 1.1.1
