--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's position comes from stream_tell after a seek, and nowhere else
--FILE--
<?php
/* php keeps a userland stream's position itself: it starts at 0 and ftell()
 * never asks the wrapper -- except that an APPEND stream asks where it starts
 * with stream_seek(0, SEEK_CUR). After a stream_seek() that answers truthy
 * php asks stream_tell(), and only an INT answer is the new position; any
 * other answer fails the seek, and a class without stream_tell() is warned
 * about. A class without stream_seek() cannot seek for the rest of the
 * stream's life, though a forward relative seek is emulated by reading. */
set_error_handler(function ($n, $s) { echo "\n  ERR[$n] $s\n"; return true; });
class W { public $context; static $tell = 'pos'; static $seek = true; public $pos = 0;
  function stream_open($p,$m,$o,&$op){ echo "[open $m]"; return true; }
  function stream_read($n){ echo "[read]"; $r = substr("0123456789abcdef", $this->pos, 4); $this->pos += strlen($r); return $r; }
  function stream_write($d){ echo "[write]"; $this->pos += strlen($d); return strlen($d); }
  function stream_eof(){ return $this->pos >= 16; }
  function stream_seek($o,$w){ echo "[seek $o $w]"; if (self::$seek === true) { $this->pos = $o; } return self::$seek; }
  function stream_tell(){ $t = self::$tell === 'pos' ? $this->pos : self::$tell; echo "[tell->", json_encode($t), "]"; return $t; }
}
class NoSeek { public $context; public $pos = 0;
  function stream_open($p,$m,$o,&$op){ return true; }
  function stream_read($n){ echo "[read]"; return $this->pos++ < 3 ? "abcd" : ""; }
  function stream_eof(){ return $this->pos > 3; }
  function stream_tell(){ echo "[tell]"; return 99; } }
class NoTell { public $context; public $pos = 0;
  function stream_open($p,$m,$o,&$op){ return true; }
  function stream_read($n){ return "abcd"; }
  function stream_eof(){ return false; }
  function stream_seek($o,$w){ echo "[seek $o $w]"; return true; } }
stream_wrapper_register('ww','W'); stream_wrapper_register('ns','NoSeek'); stream_wrapper_register('nt','NoTell');
function t($name, $fn, $mode='r', $url='ww://x') { echo "-- $name: "; $f = fopen($url, $mode); $r = $fn($f); echo " => ", json_encode($r), "\n"; fclose($f); }
t('open, ftell', fn($f) => ftell($f));
t('open a, ftell', fn($f) => ftell($f), 'a');
t('read, ftell', fn($f) => [fread($f, 2), ftell($f)]);
t('seek 3', fn($f) => [fseek($f, 3), ftell($f), fread($f, 2)]);
t('seek 3 tell 7', function($f) { W::$tell = 7; $r = [fseek($f, 3), ftell($f)]; W::$tell = 'pos'; return $r; });
t('seek, tell string', function($f) { W::$tell = "5"; $r = [fseek($f, 3), ftell($f)]; W::$tell = 'pos'; return $r; });
t('seek, tell null', function($f) { W::$tell = null; $r = [fseek($f, 3), ftell($f)]; W::$tell = 'pos'; return $r; });
t('seek false', function($f) { W::$seek = false; $r = [fseek($f, 3), ftell($f), fread($f, 2)]; W::$seek = true; return $r; });
t('seek 1', function($f) { W::$seek = 1; $r = [fseek($f, 3), ftell($f)]; W::$seek = true; return $r; });
t('seek cur', fn($f) => [fread($f, 2), fseek($f, 1, SEEK_CUR), ftell($f)]);
t('seek end', fn($f) => [fseek($f, -2, SEEK_END), ftell($f)]);
t('rewind', fn($f) => [fread($f, 2), rewind($f), ftell($f)]);
t('no seek', fn($f) => [fread($f, 2), fseek($f, 0), ftell($f), fseek($f, 1), rewind($f)], 'r', 'ns://x');
t('no seek, forward relative', fn($f) => [fread($f, 1), @fseek($f, 0), fseek($f, 6, SEEK_CUR), ftell($f), fread($f, 2), fseek($f, -1, SEEK_CUR)], 'r', 'ns://x');
t('no tell', fn($f) => [fseek($f, 2), ftell($f)], 'r', 'nt://x');
t('fgc offset', fn($f) => file_get_contents('ww://y', false, null, 3, 2));
t('stream_get_contents offset', fn($f) => stream_get_contents($f, 2, 3));
--EXPECT--
-- open, ftell: [open r] => 0
-- open a, ftell: [open a][seek 0 1][tell->0] => 0
-- read, ftell: [open r][read] => ["01",2]
-- seek 3: [open r][seek 3 0][tell->3][read] => [0,3,"34"]
-- seek 3 tell 7: [open r][seek 3 0][tell->7] => [0,7]
-- seek, tell string: [open r][seek 3 0][tell->"5"] => [-1,0]
-- seek, tell null: [open r][seek 3 0][tell->null] => [-1,0]
-- seek false: [open r][seek 3 0][read] => [-1,0,"01"]
-- seek 1: [open r][seek 3 0][tell->0] => [0,0]
-- seek cur: [open r][read] => ["01",0,3]
-- seek end: [open r][seek -2 2][tell->-2] => [0,-2]
-- rewind: [open r][read][seek 0 0][tell->0] => ["01",true,0]
-- no seek: [read]
  ERR[2] fseek(): Stream does not support seeking

  ERR[2] fseek(): Stream does not support seeking

  ERR[2] rewind(): Stream does not support seeking
 => ["ab",-1,2,-1,false]
-- no seek, forward relative: [read]
  ERR[2] fseek(): Stream does not support seeking
[read][read]
  ERR[2] fseek(): Stream does not support seeking
 => ["a",-1,0,7,"da",-1]
-- no tell: [seek 2 0]
  ERR[2] fseek(): NoTell::stream_tell is not implemented!
 => [-1,0]
-- fgc offset: [open r][open rb][seek 3 0][tell->3][read] => "34"
-- stream_get_contents offset: [open r][seek 3 0][tell->3][read] => "34"
