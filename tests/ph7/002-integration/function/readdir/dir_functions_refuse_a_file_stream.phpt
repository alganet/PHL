--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
readdir(), rewinddir() and closedir() refuse a stream that is not a directory
--FILE--
<?php
$fp = fopen(__FILE__, 'r');
$mem = fopen('php://memory', 'w+');
foreach (['readdir', 'rewinddir', 'closedir'] as $f) {
    foreach ([$fp, $mem] as $h) {
        try { var_dump($f($h)); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
    }
}
var_dump(is_resource($fp), fread($fp, 5));
$d = opendir(__DIR__);
var_dump(is_string(readdir($d)));
rewinddir($d);
closedir($d);
--EXPECT--
readdir(): Argument #1 ($dir_handle) must be a valid Directory resource
readdir(): Argument #1 ($dir_handle) must be a valid Directory resource
rewinddir(): Argument #1 ($dir_handle) must be a valid Directory resource
rewinddir(): Argument #1 ($dir_handle) must be a valid Directory resource
closedir(): Argument #1 ($dir_handle) must be a valid Directory resource
closedir(): Argument #1 ($dir_handle) must be a valid Directory resource
bool(true)
string(5) "<?php"
bool(true)
