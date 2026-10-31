--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include through a userland wrapper asks set_option and stat, and compiles the stat's size
--FILE--
<?php
/* php hands an included stream to the engine, and a userland wrapper sees it:
 * the read buffer is switched off (stream_set_option(2, 0, BUFSIZ)), the
 * engine asks the size (stream_stat()), and with a size it compiles exactly
 * that many bytes; without one it reads until a read answers nothing. A
 * repeated include_once still opens the stream and switches the buffer off
 * before closing it unread. Either method missing is php's `is not
 * implemented!` warning -- from the INCLUDING file, since the included one is
 * not running yet. parse_ini_file() opens the same way. */
set_error_handler(function ($n, $s, $f, $l) { echo "\n  ERR[$n] $s @", $f === __FILE__ ? "self" : basename($f), ":$l\n"; return true; });
class W {
  public $context;
  public static $src = "<?php echo 'ran'; return 7;";
  public static $size = 'real';
  public static $chunk = 100000;
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { echo "[open]"; return true; }
  function stream_read($n) { $r = substr(self::$src, $this->pos, min($n, self::$chunk)); echo "[read $n -> ", strlen($r), "]"; $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
  function stream_stat() {
    echo "[stat]";
    $s = self::$size === 'real' ? strlen(self::$src) : self::$size;
    return $s === null ? false : ['size' => $s];
  }
  function stream_set_option($o, $a, $b) {
    if ($o == 2 && $a === 0) $b = 'BUFSIZ';
    echo "[set_option ", json_encode([$o, $a, $b]), "]";
    return false;
  }
  function stream_close() { echo "[close]"; }
  function url_stat($p, $f) { return ['size' => strlen(self::$src), 'mode' => 0100644]; }
}
class Bare {
  public $context;
  public static $src = "<?php echo 'bare ran'; return 8;";
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { $r = substr(self::$src, $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
}
stream_wrapper_register('inc', 'W');
stream_wrapper_register('bare', 'Bare');
echo "include: "; var_dump(include 'inc://a.php');
echo "require: "; var_dump(require 'inc://b.php');
echo "include_once: "; var_dump(include_once 'inc://c.php');
echo "again: "; var_dump(include_once 'inc://c.php');
W::$size = 5; echo "stat says 5: "; var_dump(include 'inc://d.php');
W::$size = 0; echo "stat says 0: "; var_dump(include 'inc://e.php');
W::$size = null; echo "stat fails: "; var_dump(include 'inc://f.php');
W::$size = 1000; echo "stat says 1000: "; var_dump(include 'inc://g.php');
W::$size = 'real'; W::$chunk = 10; echo "short reads: "; var_dump(include 'inc://h.php');
W::$chunk = 100000; W::$src = "a=1\n";
echo "parse_ini_file: "; var_dump(parse_ini_file('inc://i.ini'));
echo "bare include: "; var_dump(include 'bare://x');
echo "done\n";
--EXPECT--
include: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][close]ranint(7)
require: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][close]ranint(7)
include_once: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][close]ranint(7)
again: [open][set_option [2,0,"BUFSIZ"]][close]bool(true)
stat says 5: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][close]int(1)
stat says 0: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][read 8192 -> 0][close]ranint(7)
stat fails: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][read 8192 -> 0][close]ranint(7)
stat says 1000: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 27][read 8192 -> 0][close]ranint(7)
short reads: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 10][read 8192 -> 10][read 8192 -> 7][close]ranint(7)
parse_ini_file: [open][set_option [2,0,"BUFSIZ"]][stat][read 8192 -> 4][close]array(1) {
  ["a"]=>
  string(1) "1"
}
bare include: 
  ERR[2] include(): Bare::stream_set_option is not implemented! @self:54

  ERR[2] include(): Bare::stream_stat is not implemented! @self:54
bare ranint(8)
done
