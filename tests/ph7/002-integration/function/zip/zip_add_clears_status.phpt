--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A successful ZipArchive add clears the status a failed one left
--EXTENSIONS--
zip
--FILE--
<?php
$file = __DIR__ . '/zip_add_clears_status.zip';
$src = __DIR__ . '/zip_add_clears_status.txt';
file_put_contents($src, 'payload');
@unlink($file);
$zip = new ZipArchive();
$zip->open($file, ZipArchive::CREATE);

$steps = [
    'add dir'           => fn() => $zip->addEmptyDir('dir'),
    'dir again'         => fn() => $zip->addEmptyDir('dir'),
    'dir, overwrite'    => fn() => $zip->addEmptyDir('dir', ZipArchive::FL_OVERWRITE),
    'string'            => fn() => $zip->addFromString('a.txt', 'x'),
    'string, no overwrite' => fn() => $zip->addFromString('a.txt', 'y', 0),
    'file'              => fn() => $zip->addFile($src, 'b.txt'),
    'file, no overwrite' => fn() => $zip->addFile($src, 'b.txt', 0, 0, 0),
    'replace'           => fn() => $zip->replaceFile($src, 0),
];
foreach ($steps as $label => $step) {
    $ok = $step();
    printf("%-21s %-5s status=%d\n", $label, var_export($ok, true), $zip->status);
}
$zip->close();
@unlink($file);
@unlink($src);
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_add_clears_status.zip"); @unlink(__DIR__ . "/zip_add_clears_status.txt"); ?>
--EXPECT--
add dir               true  status=0
dir again             false status=10
dir, overwrite        true  status=0
string                true  status=0
string, no overwrite  false status=10
file                  true  status=0
file, no overwrite    false status=10
replace               true  status=0
