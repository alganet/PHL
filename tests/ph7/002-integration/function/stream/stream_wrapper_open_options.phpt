--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's stream_open is handed the opener's options
--FILE--
<?php
/* php hands streamWrapper::stream_open() the opener's own options, less
 * REPORT_ERRORS: USE_PATH (1) when the caller asked to search the
 * include_path, STREAM_MUST_SEEK (16) for getimagesize(), STREAM_MUST_SEEK|
 * STREAM_WILL_CAST (48) for the file under a zlib stream, and
 * USE_PATH|STREAM_OPEN_FOR_INCLUDE|STREAM_OPEN_FOR_ZEND_STREAM (65665) for
 * every include, require and parse_ini_file(). */
set_error_handler(fn() => true);
class W {
  public $context;
  public static $src = "GIF89a\x01\x00\x01\x00";
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { echo "[open $m $o]"; return true; }
  function stream_read($n) { $r = substr(self::$src, $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
  function stream_stat() { return ['size' => strlen(self::$src), 'mode' => 0100644]; }
  function stream_seek($o, $w) { $this->pos = $o; return true; }
  function stream_tell() { return $this->pos; }
  function stream_set_option($o, $a, $b) { return false; }
  function url_stat($p, $f) { return ['size' => strlen(self::$src), 'mode' => 0100644]; }
  function dir_opendir($p, $o) { echo "[opendir $o]"; return true; }
  function dir_readdir() { return false; }
}
stream_wrapper_register('ww', 'W');
$t = [
  'fopen' => fn() => fopen('ww://x', 'r'),
  'fopen, include path' => fn() => fopen('ww://x', 'r', true),
  'file' => fn() => file('ww://x'),
  'file, include path' => fn() => file('ww://x', FILE_USE_INCLUDE_PATH),
  'readfile, include path' => function() { ob_start(); readfile('ww://x', true); ob_end_clean(); },
  'file_get_contents, include path' => fn() => file_get_contents('ww://x', true),
  'file_put_contents, include path' => fn() => file_put_contents('ww://x', 'a', FILE_USE_INCLUDE_PATH),
  'md5_file' => fn() => md5_file('ww://x'),
  'copy' => fn() => copy('ww://x', 'ww://y'),
  'getimagesize' => fn() => getimagesize('ww://x'),
  'SplFileObject, include path' => fn() => new SplFileObject('ww://x', 'r', true),
  'gzopen' => fn() => gzopen('ww://x', 'r'),
  'gzopen, include path' => fn() => gzopen('ww://x', 'r', 1),
  'gzfile' => fn() => gzfile('ww://x'),
  'opendir' => fn() => opendir('ww://x'),
  'get_meta_tags, include path' => fn() => get_meta_tags('ww://x', true),
];
foreach ($t as $k => $f) { echo "$k: "; try { $f(); } catch (Throwable $e) { echo get_class($e); } echo "\n"; }
W::$src = "<?php echo 'ran'; return 7;";
echo "include: "; var_dump(include 'ww://a');
echo "require_once: "; var_dump(require_once 'ww://b');
W::$src = "a=1\n";
echo "parse_ini_file: "; var_dump(parse_ini_file('ww://c'));
echo "done\n";
--EXPECT--
fopen: [open r 0]
fopen, include path: [open r 1]
file: [open rb 0]
file, include path: [open rb 1]
readfile, include path: 
file_get_contents, include path: [open rb 1]
file_put_contents, include path: [open wb 1]
md5_file: [open rb 0]
copy: [open rb 0][open wb 0]
getimagesize: [open rb 16]
SplFileObject, include path: [open r 1]
gzopen: [open r 48]
gzopen, include path: [open r 49]
gzfile: [open rb 48]
opendir: [opendir 0]
get_meta_tags, include path: [open rb 1]
include: [open rb 65665]ranint(7)
require_once: [open rb 65665]ranint(7)
parse_ini_file: [open rb 65665]array(1) {
  ["a"]=>
  string(1) "1"
}
done
