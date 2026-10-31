--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include registers a userland file under the opened_path its wrapper names
--FILE--
<?php
/* A string a userland wrapper's stream_open() puts in &$opened_path is php's
 * name for what it opened, and an include registers the file under it: it is
 * the included file's __FILE__ and __DIR__, the name an error inside it names,
 * its get_included_files() entry and its include_once identity -- so two urls
 * that open the same name are one file. Anything but a string is ignored. */
class W {
  public $context;
  public static $map = [];
  public static $src = "<?php echo '  ', __FILE__, ' | ', __DIR__, \"\\n\";";
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { echo "[open $p]"; if (array_key_exists($p, self::$map)) $op = self::$map[$p]; return true; }
  function stream_read($n) { $r = substr(self::$src, $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
  function stream_stat() { return []; }
  function url_stat($p, $f) { return ['mode' => 0100644]; }
  function stream_set_option($o, $a, $b) { return false; }
}
stream_wrapper_register('ww', 'W');
W::$map = ['ww://a' => 'ww://dir/canon', 'ww://b' => 'ww://dir/canon', 'ww://n' => 5, 'ww://m' => null, 'ww://e' => 'ww://err/named'];
include_once 'ww://a'; echo "\n";
include_once 'ww://b'; echo "\n";
include_once 'ww://dir/canon'; echo "\n";
include 'ww://b';
include 'ww://n';
include 'ww://m';
W::$src = '<?php trigger_error("inside");';
set_error_handler(function ($n, $s, $f, $l) { echo "  error \"$s\" in $f:$l\n"; return true; });
include 'ww://e';
echo json_encode(array_slice(get_included_files(), 1)), "\n";
--EXPECT--
[open ww://a]  ww://dir/canon | ww://dir

[open ww://b]
[open ww://dir/canon]
[open ww://b]  ww://dir/canon | ww://dir
[open ww://n]  ww://n | ww:
[open ww://m]  ww://m | ww:
[open ww://e]  error "inside" in ww://err/named:1
["ww:\/\/dir\/canon","ww:\/\/n","ww:\/\/m","ww:\/\/err\/named"]
