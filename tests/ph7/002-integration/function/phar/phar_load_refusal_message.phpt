--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Phar::loadPhar() throws the opening error as it is, naming the file it could not read
--EXTENSIONS--
phar
--FILE--
<?php
$dir = __DIR__ . '/phar_load_refusal.d';
@mkdir($dir);
file_put_contents("$dir/plain.txt", 'not a phar at all');
chdir($dir);
foreach (['missing.phar', 'plain.txt', '', 'sub/'] as $name) {
    try {
        var_dump(Phar::loadPhar($name));
    } catch (PharException $e) {
        echo str_replace([$dir, strtr($dir, '/', '\\'), strtr($dir, '\\', '/')], 'DIR', $e->getMessage()), "\n";
    }
}
?>
--CLEAN--
<?php @unlink(__DIR__ . "/phar_load_refusal.d/plain.txt"); @rmdir(__DIR__ . "/phar_load_refusal.d"); ?>
--EXPECT--
unable to open phar for reading "missing.phar"
internal corruption of phar "DIR/plain.txt" (truncated entry)
unable to open phar for reading ""
unable to open phar for reading "sub/"
