--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An SQLite3 blob stream keeps its database object alive
--FILE--
<?php
// The stream openBlob() answers holds its database object: the database
// stays open behind it after the script drops its own variable.
$db = new SQLite3(':memory:');
$db->exec('CREATE TABLE files (body BLOB)');
$db->exec("INSERT INTO files VALUES (x'636f6e74656e7473')");
$blob = $db->openBlob('files', 'body', 1);
unset($db);
var_dump(fread($blob, 100));
var_dump(feof($blob));
fclose($blob);
echo "closed\n";
--EXPECT--
string(8) "contents"
bool(true)
closed
