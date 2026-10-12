--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SplFileObject: the first warning raised while it opens is its exception
--DESCRIPTION--
php opens under EH_THROW (zend_replace_error_handling): the FIRST warning
raised anywhere inside the open -- the stream layer's unknown-scheme
sentence, a userland wrapper with no url_stat, the wrapper's own
E_USER_WARNING -- is thrown as the RuntimeException, and later ones are
dropped. `@` cannot keep it a warning, error_get_last() never sees it, and no
user error handler is called for anything raised in the window, a notice
included. A wrapper whose stream_open THROWS is answered by that exception
alone, with nothing raised over it.
--FILE--
<?php
class N { public $context; static $log = [];
  function stream_open($p, $m, $o, &$op) { self::$log[] = "open $p"; return false; } }
class U { public $context; static $mode;
  function url_stat($p, $f) { return false; }
  function stream_open($p, $m, $o, &$op) {
    if (self::$mode == 'warn') { trigger_error("w1", E_USER_WARNING); trigger_error("w2", E_USER_WARNING); return true; }
    if (self::$mode == 'notice') { trigger_error("n1", E_USER_NOTICE); return false; }
    if (self::$mode == 'dep') { trigger_error("d1", E_USER_DEPRECATED); return true; }
    if (self::$mode == 'throw') { throw new Exception("boom"); }
    return false; }
  function stream_read($n) { return "line\n"; } function stream_eof() { return false; } function stream_stat() { return []; }
}
stream_wrapper_register('nn', 'N'); stream_wrapper_register('uu', 'U');
function t($label, $f) {
  echo "== $label\n";
  error_clear_last();
  try { $o = $f(); echo "ok ", get_class($o), "\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
  $l = error_get_last(); echo "last: ", $l ? $l['message'] : '-', "\n";
  echo "log: ", implode(',', N::$log), "\n"; N::$log = [];
}
t('zz', fn() => new SplFileObject('zz://x'));
t('zz @', fn() => @new SplFileObject('zz://x'));
t('zz openFile', fn() => (new SplFileInfo('zz://x'))->openFile());
t('nn', fn() => new SplFileObject('nn://x'));
foreach (['warn', 'notice', 'dep', 'throw', 'decline'] as $m) { U::$mode = $m; t("uu $m", fn() => @new SplFileObject('uu://x')); }
set_error_handler(function ($no, $msg) { echo "handler: $no $msg\n"; return true; });
t('zz handler', fn() => new SplFileObject('zz://x'));
U::$mode = 'notice'; t('uu notice handler', fn() => @new SplFileObject('uu://x'));
U::$mode = 'throw'; t('uu throw handler', fn() => new SplFileObject('uu://x'));
t('fopen after', fn() => fopen('zz://x', 'r') ?: new ArrayObject());
restore_error_handler();
?>
--EXPECT--
== zz
RuntimeException: SplFileObject::__construct(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP?
last: -
log: 
== zz @
RuntimeException: SplFileObject::__construct(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP?
last: -
log: 
== zz openFile
RuntimeException: SplFileInfo::openFile(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP?
last: -
log: 
== nn
RuntimeException: SplFileObject::__construct(): N::url_stat is not implemented!
last: -
log: 
== uu warn
RuntimeException: w1
last: -
log: 
== uu notice
RuntimeException: SplFileObject::__construct(uu://x): Failed to open stream: "U::stream_open" call failed
last: n1
log: 
== uu dep
ok SplFileObject
last: d1
log: 
== uu throw
Exception: boom
last: -
log: 
== uu decline
RuntimeException: SplFileObject::__construct(uu://x): Failed to open stream: "U::stream_open" call failed
last: -
log: 
== zz handler
RuntimeException: SplFileObject::__construct(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP?
last: -
log: 
== uu notice handler
RuntimeException: SplFileObject::__construct(uu://x): Failed to open stream: "U::stream_open" call failed
last: n1
log: 
== uu throw handler
Exception: boom
last: -
log: 
== fopen after
handler: 2 fopen(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP?
handler: 2 fopen(zz://x): Failed to open stream: No such file or directory
ok ArrayObject
last: -
log: 
