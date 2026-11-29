--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
libxml's file loaders ask a userland wrapper's url_stat before opening
--FILE--
<?php
/* php's libxml loaders stat a file QUIETLY before reading it, through the
 * wrapper's own url_stat(): a userland wrapper that answers no is a file that
 * is not there (libxml's warning alone, nothing opened), one without the
 * method is php's `is not implemented!` and the same, and one that throws ends
 * the load. A wrapper that refuses the open itself gets the stream layer's
 * warning before libxml's, and a scheme nothing answers to is named. */
// libxml 2.13 reworded its loader's warning ("failed to load external entity
// \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
set_error_handler(function ($n, $s) { echo "  ERR[$n] ", preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', $s), "\n"; return true; });
class W { public $context; public $pos = 0; static $src = '<r/>'; static $stat = true; static $open = true;
  function stream_open($p, $m, $o, &$op) { echo "[open]"; return self::$open; }
  function stream_read($n) { $r = substr(self::$src, $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
  function url_stat($p, $f) { echo "[url_stat $f]"; if (self::$stat instanceof Exception) throw self::$stat; return self::$stat ? ['mode' => 0100644] : false; } }
class NoStat { public $context; public $pos = 0;
  function stream_open($p, $m, $o, &$op) { echo "[open]"; return true; }
  function stream_read($n) { $r = substr('<r/>', $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= 4; } }
stream_wrapper_register('ww', 'W'); stream_wrapper_register('ns', 'NoStat');
foreach ([[true,true],[false,true],[true,false],[new Exception('stat threw'),true]] as [$st,$op]) {
  W::$stat = $st; W::$open = $op;
  echo "-- stat=", is_object($st) ? 'throw' : json_encode($st), " open=", json_encode($op), "\n";
  try { $d = new DOMDocument; echo "  load: "; var_dump($d->load('ww://a.xml')); } catch (Exception $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
  try { echo "  sxe: "; var_dump((bool)simplexml_load_file('ww://b.xml')); } catch (Exception $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo "-- no url_stat\n"; $d = new DOMDocument; echo "  load: "; var_dump($d->load('ns://a.xml'));
echo "  loadHTMLFile: "; var_dump($d->loadHTMLFile('ns://h.html'));
echo "-- unknown scheme\n"; echo "  load: "; var_dump($d->load('zz://a.xml'));
--EXPECT--
-- stat=true open=true
  load: [url_stat 2][open]bool(true)
  sxe: [url_stat 2][open]bool(false)
-- stat=false open=true
  load: [url_stat 2]  ERR[2] DOMDocument::load(): I/O warning : failed to load "ww://a.xml"
bool(false)
  sxe: [url_stat 2]  ERR[2] simplexml_load_file(): I/O warning : failed to load "ww://b.xml"
bool(false)
-- stat=true open=false
  load: [url_stat 2][open]  ERR[2] DOMDocument::load(ww://a.xml): Failed to open stream: "W::stream_open" call failed
  ERR[2] DOMDocument::load(): I/O warning : failed to load "ww://a.xml"
bool(false)
  sxe: [url_stat 2][open]  ERR[2] simplexml_load_file(ww://b.xml): Failed to open stream: "W::stream_open" call failed
  ERR[2] simplexml_load_file(): I/O warning : failed to load "ww://b.xml"
bool(false)
-- stat=throw open=true
  load: [url_stat 2]Exception: stat threw
  sxe: [url_stat 2]Exception: stat threw
-- no url_stat
  load:   ERR[2] DOMDocument::load(): NoStat::url_stat is not implemented!
  ERR[2] DOMDocument::load(): I/O warning : failed to load "ns://a.xml"
bool(false)
  loadHTMLFile:   ERR[2] DOMDocument::loadHTMLFile(): NoStat::url_stat is not implemented!
  ERR[2] DOMDocument::loadHTMLFile(): I/O warning : failed to load "ns://h.html"
bool(false)
-- unknown scheme
  load:   ERR[2] DOMDocument::load(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP?
  ERR[2] DOMDocument::load(): I/O warning : failed to load "zz://a.xml"
bool(false)
