--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
addGlob() and addPattern() read their options without converting the caller's array
--EXTENSIONS--
zip
--FILE--
<?php
$dir = __DIR__ . '/zip_options_not_retyped.d';
@mkdir($dir);
file_put_contents("$dir/a.txt", 'a');
$zip = new ZipArchive();
$zip->open("$dir/out.zip", ZipArchive::CREATE | ZipArchive::OVERWRITE);
// php only warns about these two types; reading them must not convert them
$options = ['remove_all_path' => 1, 'comp_method' => '0', 'add_path' => 'x/'];
@$zip->addGlob("$dir/*.txt", 0, $options);
@$zip->addPattern('/\.txt$/', $dir, $options);
var_dump($options);
var_dump($zip->getNameIndex(0));
$zip->close();
@unlink("$dir/out.zip");
?>
--CLEAN--
<?php $d = __DIR__ . "/zip_options_not_retyped.d"; @unlink("$d/out.zip"); @unlink("$d/a.txt"); @rmdir($d); ?>
--EXPECT--
array(3) {
  ["remove_all_path"]=>
  int(1)
  ["comp_method"]=>
  string(1) "0"
  ["add_path"]=>
  string(2) "x/"
}
string(7) "x/a.txt"
