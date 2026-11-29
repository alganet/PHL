--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_select() waits on what a userland wrapper's stream_cast answers
--FILE--
<?php
/* stream_select() on a userland stream waits on the stream its
 * stream_cast(STREAM_CAST_FOR_SELECT) answers -- asked on both of php's walks,
 * building the sets and reading them back. A falsy answer, the stream itself
 * (`must not return itself`) or a stream with no descriptor of its own is
 * php's "Cannot represent" warning, the inner stream's first; an answer that is
 * not a stream at all is php's TypeError; a class without the method is php's
 * `is not implemented!`. Every stream with no descriptor is warned about on
 * both walks, not only a userland one. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class C {
  public $context;
  public static $inner;
  public static $ans = 'inner';
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_cast($as) {
    echo "[cast $as]";
    if (self::$ans instanceof Exception) throw self::$ans;
    return self::$ans === 'inner' ? self::$inner : self::$ans;
  }
}
class NoCast { public $context; function stream_open($p, $m, $o, &$op) { return true; } }
stream_wrapper_register('cc', 'C');
stream_wrapper_register('nc', 'NoCast');
function pair() {
  // Windows pairs AF_INET only (php's socketpair emulation); asking it for a
  // unix pair warns, and the handler above prints even a silenced warning
  return DIRECTORY_SEPARATOR === '\\'
    ? stream_socket_pair(STREAM_PF_INET, STREAM_SOCK_STREAM, STREAM_IPPROTO_IP)
    : stream_socket_pair(STREAM_PF_UNIX, STREAM_SOCK_STREAM, 0);
}
[$a, $b] = pair();
[$c, $d] = pair();
C::$inner = $a;
fwrite($b, "x");
foreach (['inner', false, null, 5, 'str', 'self', 'mem', new Exception('cast threw')] as $ans) {
  C::$ans = $ans === 'mem' ? fopen('php://memory', 'r') : $ans;
  $f = fopen('cc://x', 'r');
  if ($ans === 'self') C::$ans = $f;
  $r = [$f, $c]; $w = $e = null;
  echo "-- ", is_object($ans) ? 'throws' : json_encode($ans), ": ";
  try { var_dump(stream_select($r, $w, $e, $ans === 'inner' ? 1 : 0)); var_dump(count($r)); }
  catch (Throwable $t) { echo get_class($t), ": ", $t->getMessage(), "\n"; }
}
C::$ans = 'inner';
$f = fopen('cc://x', 'r'); $r = []; $w = [$f]; $e = null;
echo "-- write set: "; var_dump(stream_select($r, $w, $e, 1), count($w));
$f = fopen('nc://x', 'r'); $r = [$f, $c]; $w = $e = null;
echo "-- no stream_cast: "; var_dump(stream_select($r, $w, $e, 0));
$f = fopen('cc://x', 'r'); $r = ['k' => $f]; $w = $e = null;
echo "-- keys kept: "; var_dump(stream_select($r, $w, $e, 1), array_keys($r));
$m = fopen('php://memory', 'r'); $r = [$m, $c]; $w = $e = null;
echo "-- php://memory: "; var_dump(stream_select($r, $w, $e, 0));
echo "done\n";
--EXPECT--
-- "inner": [cast 3][cast 3]int(1)
int(1)
-- false: [cast 3]  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
[cast 3]  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
int(0)
int(0)
-- null: [cast 3]  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
[cast 3]  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
int(0)
int(0)
-- 5: [cast 3]TypeError: stream_select(): supplied argument is not a valid stream resource
-- "str": [cast 3]TypeError: stream_select(): supplied argument is not a valid stream resource
-- "self": [cast 3]  ERR[2] stream_select(): C::stream_cast must not return itself
  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
[cast 3]  ERR[2] stream_select(): C::stream_cast must not return itself
  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
int(0)
int(0)
-- "mem": [cast 3]  ERR[2] stream_select(): Cannot represent a stream of type MEMORY as a select()able descriptor
  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
[cast 3]  ERR[2] stream_select(): Cannot represent a stream of type MEMORY as a select()able descriptor
  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
int(0)
int(0)
-- throws: [cast 3]Exception: cast threw
-- write set: [cast 3][cast 3]int(1)
int(1)
-- no stream_cast:   ERR[2] stream_select(): NoCast::stream_cast is not implemented!
  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
  ERR[2] stream_select(): NoCast::stream_cast is not implemented!
  ERR[2] stream_select(): Cannot represent a stream of type user-space as a select()able descriptor
int(0)
-- keys kept: [cast 3][cast 3]int(1)
array(1) {
  [0]=>
  string(1) "k"
}
-- php://memory:   ERR[2] stream_select(): Cannot represent a stream of type MEMORY as a select()able descriptor
  ERR[2] stream_select(): Cannot represent a stream of type MEMORY as a select()able descriptor
int(0)
done
