--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's stat cache answers a userland wrapper's path again without url_stat
--FILE--
<?php
/* php's stat cache answers the same name again from its last stat -- one entry
 * for a stat, one for an lstat (an lstat that is not a link fills both) -- so a
 * userland wrapper's url_stat() is not asked twice, and a wrapper's own
 * unlink(), rename() or open does not drop the entry: php says is_file() is
 * still true after unlink() until clearstatcache(). A failed stat is not kept.
 * Anything the plain-files layer does -- a stat, a read, a write of a plain
 * file -- drops the entry. */
class W {
  public $context;
  public static $files = ['f' => 1];
  function url_stat($p, $fl) { $n = substr($p, 5); echo "[url_stat $n]"; return isset(self::$files[$n]) ? ['mode' => 0100644, 'size' => self::$files[$n]] : false; }
  function unlink($p) { unset(self::$files[substr($p, 5)]); return true; }
  function rename($a, $b) { return true; }
  function stream_open($p, $m, $o, &$op) { self::$files[substr($p, 5)] = 0; return true; }
}
stream_wrapper_register('ww', 'W');
echo "is_file: "; var_dump(is_file('ww://f'));
echo "filesize, cached: "; var_dump(filesize('ww://f'));
echo "after the wrapper's unlink: "; unlink('ww://f'); var_dump(is_file('ww://f'), file_exists('ww://f'));
echo "after clearstatcache: "; clearstatcache(); var_dump(file_exists('ww://f'));
echo "a failure is not kept: "; var_dump(file_exists('ww://g'), file_exists('ww://g'));
W::$files['h'] = 5;
echo "lstat then stat: "; var_dump(is_link('ww://h'), is_file('ww://h'));
echo "stat then lstat: "; var_dump(is_file('ww://h'), is_link('ww://h'));
echo "another name: "; var_dump(is_file('ww://f2'), is_file('ww://h'));
echo "the wrapper's rename and open: "; rename('ww://h', 'ww://i'); fclose(fopen('ww://h', 'w')); var_dump(is_file('ww://h'));
echo "SplFileInfo, stat(): "; $s = new SplFileInfo('ww://h'); var_dump($s->getSize(), stat('ww://h')['size']);
$t = tempnam(sys_get_temp_dir(), 'phl');
file_put_contents($t, 'abc');
echo "\nafter a plain stat: "; var_dump(is_file($t), is_file('ww://h'));
echo "after a plain read: "; file_get_contents($t); var_dump(is_file('ww://h'));
echo "after a plain write: "; $fp = fopen($t, 'w'); var_dump(is_file('ww://h')); fwrite($fp, 'x'); var_dump(is_file('ww://h')); fclose($fp);
unlink($t);
echo "done\n";
--EXPECT--
is_file: [url_stat f]bool(true)
filesize, cached: int(1)
after the wrapper's unlink: bool(true)
bool(true)
after clearstatcache: [url_stat f]bool(false)
a failure is not kept: [url_stat g][url_stat g]bool(false)
bool(false)
lstat then stat: [url_stat h]bool(false)
bool(true)
stat then lstat: bool(true)
bool(false)
another name: [url_stat f2]bool(false)
bool(true)
the wrapper's rename and open: bool(true)
SplFileInfo, stat(): int(5)
int(5)

after a plain stat: [url_stat h]bool(true)
bool(true)
after a plain read: [url_stat h]bool(true)
after a plain write: [url_stat h]bool(true)
[url_stat h]bool(true)
done
