--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
dir_opendir finds the context php resolved for the open
--FILE--
<?php
/* A userland wrapper's dir_opendir() finds in `$context` what php resolved
 * for the open: the context passed to opendir() or dir(), the default one when
 * none was -- for DirectoryIterator and its family too -- and NULL for a
 * scandir() given none, which hands its own argument along. */
class W {
  public $context;
  public static $want;
  function dir_opendir($p, $o) {
    echo "  ", $p, ": ";
    if ($this->context === null) echo "NULL\n";
    else echo $this->context === self::$want ? "the expected context\n" : "ANOTHER context\n";
    return true;
  }
  function dir_readdir() { return false; }
  function dir_closedir() { return true; }
  function url_stat($p, $f) { return ['mode' => 0040755]; }
}
stream_wrapper_register('ww', 'W');
W::$want = stream_context_get_default();
opendir('ww://opendir');
dir('ww://dir');
new DirectoryIterator('ww://DirectoryIterator');
new FilesystemIterator('ww://FilesystemIterator');
new RecursiveDirectoryIterator('ww://RecursiveDirectoryIterator');
W::$want = null;
scandir('ww://scandir');
$c = stream_context_create(['ww' => ['k' => 1]]);
W::$want = $c;
opendir('ww://opendir-with', $c);
dir('ww://dir-with', $c);
scandir('ww://scandir-with', SCANDIR_SORT_ASCENDING, $c);
echo "done\n";
--EXPECT--
  ww://opendir: the expected context
  ww://dir: the expected context
  ww://DirectoryIterator: the expected context
  ww://FilesystemIterator: the expected context
  ww://RecursiveDirectoryIterator: the expected context
  ww://scandir: NULL
  ww://opendir-with: the expected context
  ww://dir-with: the expected context
  ww://scandir-with: the expected context
done
