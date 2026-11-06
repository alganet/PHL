--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir under PharData::extractTo(): a destination outside it is warned about twice and refused before any directory is made
--EXTENSIONS--
phar
--FILE--
<?php
$D = __DIR__ . '/open_basedir_phar_extract.d';
@mkdir($D); @mkdir("$D/in");
$p = new PharData("$D/in/a.tar");
$p['sub/a.txt'] = 'A';
$N = str_replace('\\', '/', $D);
$norm = fn($s) => str_replace($N, 'D', str_replace('\\', '/', (string)$s));
set_error_handler(function ($n, $s) use ($norm) { echo "  W: ", $norm($s), "\n"; return true; });
ini_set('open_basedir', "$D/in");
foreach (["$D/in/../out", "$D/in/ok"] as $to) {
    try {
        var_dump($p->extractTo($to));
    } catch (Exception $e) {
        echo get_class($e), ': ', $norm($e->getMessage()), "\n";
    }
}
var_dump(is_dir("$D/out"), file_get_contents("$D/in/ok/sub/a.txt"));
?>
--CLEAN--
<?php
$D = __DIR__ . '/open_basedir_phar_extract.d';
@unlink("$D/in/ok/sub/a.txt"); @rmdir("$D/in/ok/sub"); @rmdir("$D/in/ok");
@unlink("$D/out/sub/a.txt"); @rmdir("$D/out/sub");
@unlink("$D/in/a.tar"); @rmdir("$D/in"); @rmdir("$D/out"); @rmdir($D);
?>
--EXPECT--
  W: PharData::extractTo(): open_basedir restriction in effect. File(D/in/../out) is not within the allowed path(s): (D/in)
  W: PharData::extractTo(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
RuntimeException: Unable to create path "D/in/../out" for extraction
bool(true)
  W: is_dir(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
bool(false)
string(1) "A"
