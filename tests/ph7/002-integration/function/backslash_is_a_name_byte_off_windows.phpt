--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Off Windows a backslash in a path is a name byte to path expansion
--SKIPIF--
<?php if (stripos(PHP_OS, "WIN") === 0) echo "skip a backslash separates on Windows"; elseif (!class_exists("ZipArchive") || !class_exists("SQLite3")) echo "skip needs zip and sqlite3"; ?>
--FILE--
<?php
// Off Windows a backslash is an ordinary byte of a file name, not a separator:
// php's path expansion splits on `/` alone, so `folder\with\backslashes` is ONE
// directory to ZipArchive::addFile(), to the archive's own name and to SQLite3.
$root = sys_get_temp_dir() . '/phl_bslash_' . getmypid();
mkdir($root . '/folder\with\backslashes', 0777, true);
file_put_contents($root . '/folder\with\backslashes/README.md', "# doc\n");
chdir($root);
$z = new ZipArchive();
var_dump($z->open('a\b.zip', ZipArchive::CREATE));
var_dump($z->addFile($root . '/folder\with\backslashes/README.md', 'folder\with\backslashes/README.md'));
echo basename($z->filename), "\n";
var_dump($z->close());
$z->open('a\b.zip');
var_dump($z->getNameIndex(0), $z->getFromIndex(0));
$z->close();
$db = new SQLite3('c\d.db'); $db->exec('CREATE TABLE t (a)'); $db->close();
$ls = array_values(array_diff(scandir('.'), ['.', '..'])); sort($ls); print_r($ls);
unlink('a\b.zip'); unlink('c\d.db');
unlink($root . '/folder\with\backslashes/README.md'); rmdir($root . '/folder\with\backslashes');
chdir(sys_get_temp_dir()); rmdir($root);
--EXPECT--
bool(true)
bool(true)
a\b.zip
bool(true)
string(33) "folder\with\backslashes/README.md"
string(6) "# doc
"
Array
(
    [0] => a\b.zip
    [1] => c\d.db
    [2] => folder\with\backslashes
)
