--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
gzopen(), gzfile() and readgzfile() asked to use the include_path look the file up along it
--EXTENSIONS--
zlib
--FILE--
<?php
$d = __DIR__ . '/zlib_use_include_path.d';
@mkdir("$d/lib", 0777, true);
file_put_contents("$d/lib/found.gz", gzencode("from the include_path\n"));
set_include_path("$d/lib");
$h = gzopen('found.gz', 'r', true);
var_dump($h !== false);
echo gzread($h, 100);
gzclose($h);
var_dump(gzfile('found.gz', true));
readgzfile('found.gz', true);
var_dump(@gzopen('found.gz', 'r'));   // without the flag: not looked for
unlink("$d/lib/found.gz");
rmdir("$d/lib");
rmdir($d);
?>
--CLEAN--
<?php
$d = __DIR__ . '/zlib_use_include_path.d';
@unlink("$d/lib/found.gz"); @rmdir("$d/lib"); @rmdir($d);
?>
--EXPECT--
bool(true)
from the include_path
array(1) {
  [0]=>
  string(22) "from the include_path
"
}
from the include_path
bool(false)
