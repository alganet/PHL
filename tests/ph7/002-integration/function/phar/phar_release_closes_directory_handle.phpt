--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive going away closes the directory handle its walk opened
--DESCRIPTION--
Phar and PharData extend RecursiveDirectoryIterator, and an inherited body
(var_dump() of the archive, a walk, getFilename()) can leave a directory
handle keyed by the instance. Releasing the archive must close it too, or
the next directory iterator allocated at the same address refuses with
"Directory object is already initialized". A userland subclass releases
through the same hook.
--FILE--
<?php
$t = sys_get_temp_dir() . '/phlt-pharrel-' . getmypid() . '.tar';
@unlink($t);
$p = new PharData($t);
$p->addFromString('a.txt', 'A');
$p->addFromString('d/b.txt', 'B');
unset($p);
class MD extends PharData {}
$bad = 0;
foreach (['PharData', 'MD'] as $cls) {
    for ($i = 0; $i < 20; $i++) {
        $p = new $cls($t);
        ob_start();
        var_dump($p);
        foreach ($p as $k => $v) {}
        $p->getFilename();
        ob_end_clean();
        unset($p, $k, $v);
        foreach (['RecursiveDirectoryIterator', 'FilesystemIterator', 'DirectoryIterator'] as $it) {
            try {
                $d = new $it(__DIR__);
                unset($d);
            } catch (Throwable $e) {
                $bad++;
                echo $cls, ' ', $i, ' ', $it, ': ', get_class($e), ': ', $e->getMessage(), "\n";
            }
        }
    }
}
echo "refusals: $bad\n";
Phar::unlinkArchive($t);
var_dump(file_exists($t));
?>
--EXPECT--
refusals: 0
bool(false)
