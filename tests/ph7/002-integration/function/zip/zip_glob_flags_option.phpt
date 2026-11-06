--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
addGlob() and addPattern() take their entry flags from the flags option, FL_OVERWRITE by default
--EXTENSIONS--
zip
--FILE--
<?php
$dir = __DIR__ . '/zip_glob_flags_option.d';
@mkdir($dir);
file_put_contents("$dir/one.txt", 'fresh one');
$archive = "$dir/out.zip";
foreach ([
    'addGlob, no options'      => fn($z) => $z->addGlob("$dir/*.txt"),
    'addGlob, flags 0'         => fn($z) => $z->addGlob("$dir/*.txt", 0, ['flags' => 0]),
    'addPattern, no options'   => fn($z) => $z->addPattern('/\.txt$/', $dir),
    'addPattern, flags 0'      => fn($z) => $z->addPattern('/\.txt$/', $dir, ['flags' => 0]),
] as $label => $add) {
    @unlink($archive);
    $zip = new ZipArchive();
    $zip->open($archive, ZipArchive::CREATE);
    $zip->addFromString("$dir/one.txt", 'stale');
    $added = $add($zip);
    echo $label, ': ', is_array($added) ? count($added) . ' added' : 'false', ', status ', $zip->status, "\n";
    $zip->close();
    $zip->open($archive);
    echo '  stored: ', $zip->getFromName("$dir/one.txt"), "\n";
    $zip->close();
}
@unlink($archive);
?>
--CLEAN--
<?php $d = __DIR__ . "/zip_glob_flags_option.d"; @unlink("$d/out.zip"); @unlink("$d/one.txt"); @rmdir($d); ?>
--EXPECT--
addGlob, no options: 1 added, status 0
  stored: fresh one
addGlob, flags 0: false, status 10
  stored: stale
addPattern, no options: 1 added, status 0
  stored: fresh one
addPattern, flags 0: false, status 10
  stored: stale
