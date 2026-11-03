--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fclose() of a userland stream from inside its own read, write, seek or cast is refused
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php marks the stream unclosable while its read (stream_read and the
 * stream_eof after it), write, seek (stream_seek and stream_tell) or cast calls
 * into the wrapper: fclose() there warns and answers false, and the op goes on.
 * stream_flush() is not guarded -- closing from there closes the stream. */
class Closer {
    public $context;
    public static $h;
    private $pos = 0;
    function stream_open($p, $m, $o, &$op) { return true; }
    private function tryClose($op) { echo "$op: "; var_dump(fclose(self::$h)); }
    function stream_read($n) { $this->tryClose('read'); return $this->pos++ ? '' : 'ab'; }
    function stream_eof() { $this->tryClose('eof'); return $this->pos > 1; }
    function stream_write($d) { $this->tryClose('write'); return strlen($d); }
    function stream_seek($o, $w) { $this->tryClose('seek'); $this->pos = $o; return true; }
    function stream_tell() { $this->tryClose('tell'); return $this->pos; }
    function stream_cast($as) { $this->tryClose('cast'); return false; }
    function stream_flush() { $this->tryClose('flush'); return true; }
}
stream_wrapper_register('closer', 'Closer');
Closer::$h = $h = fopen('closer://x', 'r+');
var_dump(fread($h, 10));
var_dump(fwrite($h, "xyz"));
var_dump(fseek($h, 0));
$r = [$h]; $w = $e = null;
try { stream_select($r, $w, $e, 0); } catch (ValueError $ex) { echo $ex->getMessage(), "\n"; }
var_dump(is_resource($h));
var_dump(fflush($h));
var_dump(is_resource($h));
echo "done\n";
--EXPECTF--
read: 
Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 11
bool(false)
eof: 
Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 11
bool(false)
string(2) "ab"
write: 
Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 11
bool(false)
int(3)
seek: 
Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 11
bool(false)
tell: 
Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 11
bool(false)
int(0)
cast: 
Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 11
bool(false)

Warning: stream_select(): Cannot represent a stream of type user-space as a select()able descriptor in %s on line 26
No stream arrays were passed
bool(true)
flush: bool(true)
bool(true)
bool(false)
done
