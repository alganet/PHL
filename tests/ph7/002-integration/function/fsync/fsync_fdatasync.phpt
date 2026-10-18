--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fsync() and fdatasync() sync a plain file and refuse every other stream
--FILE--
<?php
// fsync()/fdatasync() (php 8.1) push a file's writes to the disk. Only a plain file
// can: anything else is php's warning and false.
set_error_handler(function ($no, $str) { echo "  [$no] $str\n"; return true; });
$f = tempnam(sys_get_temp_dir(), 'fs');
$h = fopen($f, 'w');
fwrite($h, 'data');
var_dump(fsync($h), fdatasync($h), filesize($f));
fclose($h);
$r = fopen($f, 'r');
var_dump(fsync($r));
fclose($r);
unlink($f);
foreach (['php://memory', 'php://temp', 'php://output'] as $u) {
    $s = fopen($u, 'w');
    echo "$u:\n";
    var_dump(fsync($s), fdatasync($s));
    fclose($s);
}
$d = opendir(sys_get_temp_dir());
try { var_dump(fsync($d)); } catch (TypeError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
closedir($d);
try { fsync($h); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { fsync('x'); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
foreach (['fsync', 'fdatasync'] as $fn) { $rf = new ReflectionFunction($fn); echo $fn, ' ', $rf->getExtensionName(), ' ', $rf->getParameters()[0]->getName(), ' ', $rf->getReturnType(), "\n"; }
--EXPECT--
bool(true)
bool(true)
int(4)
bool(true)
php://memory:
  [2] fsync(): Can't fsync this stream!
  [2] fdatasync(): Can't fsync this stream!
bool(false)
bool(false)
php://temp:
  [2] fsync(): Can't fsync this stream!
  [2] fdatasync(): Can't fsync this stream!
bool(false)
bool(false)
php://output:
  [2] fsync(): Can't fsync this stream!
  [2] fdatasync(): Can't fsync this stream!
bool(false)
bool(false)
  [2] fsync(): Can't fsync this stream!
bool(false)
fsync(): Argument #1 ($stream) must be an open stream resource
fsync(): Argument #1 ($stream) must be of type resource, string given
fsync standard stream bool
fdatasync standard stream bool
