--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
linkinfo() answers lstat()'s device, and -1 with the errno text when there is nothing to lstat
--FILE--
<?php
// linkinfo() is lstat()'s st_dev, for a link or anything else; a path that cannot be
// lstat()ed is strerror()'s warning and -1.
set_error_handler(function ($no, $str) { echo "  [$no] $str\n"; return true; });
$d = sys_get_temp_dir() . '/phl_li_' . getmypid();
@mkdir($d);
file_put_contents("$d/f", 'x');
@symlink("$d/f", "$d/l");
$dev = lstat("$d/f")['dev'];
var_dump(linkinfo("$d/f") === $dev, is_link("$d/l") ? linkinfo("$d/l") === lstat("$d/l")['dev'] : true);
var_dump(linkinfo("$d/nope"));
var_dump(linkinfo($d) === lstat($d)['dev']);
try { linkinfo(""); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
var_dump(@linkinfo(""));
try { linkinfo("a\0b"); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
@unlink("$d/l"); unlink("$d/f"); rmdir($d);
$r = new ReflectionFunction('linkinfo');
echo $r->getExtensionName(), ' ', $r->getParameters()[0]->getType(), ' $', $r->getParameters()[0]->getName(), ': ', $r->getReturnType(), "\n";
--EXPECT--
bool(true)
bool(true)
  [2] linkinfo(): No such file or directory
int(-1)
bool(true)
  [2] linkinfo(): No such file or directory
  [2] linkinfo(): No such file or directory
int(-1)
linkinfo(): Argument #1 ($path) must not contain any null bytes
standard string $path: int|false
