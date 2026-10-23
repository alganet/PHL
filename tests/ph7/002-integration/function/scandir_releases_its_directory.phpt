--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
scandir() lets go of the directory it opened, so listing in a loop does not grow memory, and the listing and its two orders are as before
--FILE--
<?php
/* scandir() lets go of the directory it opened: listing in a loop does not grow memory. */
$d = sys_get_temp_dir() . '/phl_scandir_' . getmypid();
@mkdir($d);
touch("$d/b"); touch("$d/a");
$m = memory_get_usage();
for ($i = 0; $i < 3000; $i++) { scandir($d); }
echo memory_get_usage() - $m > 65536 ? "grows\n" : "flat\n";
var_dump(scandir($d), scandir($d, SCANDIR_SORT_DESCENDING));
unlink("$d/a"); unlink("$d/b"); rmdir($d);
--EXPECT--
flat
array(4) {
  [0]=>
  string(1) "."
  [1]=>
  string(2) ".."
  [2]=>
  string(1) "a"
  [3]=>
  string(1) "b"
}
array(4) {
  [0]=>
  string(1) "b"
  [1]=>
  string(1) "a"
  [2]=>
  string(2) ".."
  [3]=>
  string(1) "."
}
