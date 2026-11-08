--TEST--
SQLite3::loadExtension() resolves the path and refuses one outside sqlite3.extension_dir as php does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
sqlite3.extension_dir=.
--FILE--
<?php
// php joins sqlite3.extension_dir and the name, REALPATHs the join, and refuses
// a resolved path the directory -- compared as it is written -- does not prefix:
// a relative "." prefixes no absolute path, so nothing loads from it.
$dir = sys_get_temp_dir() . '/phl_sqle_' . getmypid();
@mkdir($dir);
chdir($dir);
touch('present.txt');
$db = new SQLite3(':memory:');
var_dump($db->loadExtension('present.txt'));
var_dump($db->loadExtension('absent.txt'));
try { $db->loadExtension(''); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
unlink('present.txt');
chdir(sys_get_temp_dir());
rmdir($dir);
--EXPECTF--

Warning: SQLite3::loadExtension(): Unable to open extensions outside the defined directory in %s on line 10
bool(false)

Warning: SQLite3::loadExtension(): Unable to load extension at '.%sabsent.txt' in %s on line 11
bool(false)
SQLite3::loadExtension(): Argument #1 ($name) must not be empty
