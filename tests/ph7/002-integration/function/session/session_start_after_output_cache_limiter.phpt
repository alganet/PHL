--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_start() after output without cookies fails on its cache limiter, after reading the session
--DESCRIPTION--
With session.use_cookies off, php does not refuse a start after output up
front: it opens and reads the session, then finds the cache limiter can no
longer be sent, closes the handler again and fails. $options are refused
too, as any session ini write after output is.
--INI--
session.use_cookies=0
session.cache_limiter=nocache
session.gc_probability=0
--FILE--
<?php
class H implements SessionHandlerInterface {
    public array $log = [];
    function open($p, $n): bool { $this->log[] = "open"; return true; }
    function close(): bool { $this->log[] = "close"; return true; }
    function read($id): string|false { $this->log[] = "read"; return 'a|i:1;'; }
    function write($id, $d): bool { $this->log[] = "write"; return true; }
    function destroy($id): bool { $this->log[] = "destroy"; return true; }
    function gc($m): int|false { $this->log[] = "gc"; return 0; }
}
$h = new H;
session_set_save_handler($h);
set_error_handler(function ($no, $msg) {
    echo "warning: ", preg_replace('~ \(sent from .*\)~', '', $msg), "\n";
    return true;
});
echo "output\n";
var_dump(session_start(), session_status(), session_id() === "", $_SESSION ?? null);
var_dump(session_start(['cache_limiter' => '', 'read_and_close' => true]), session_status());
session_write_close();
echo implode(",", $h->log), "\n";
--EXPECT--
output
warning: session_start(): Session cache limiter cannot be sent after headers have already been sent
bool(false)
int(1)
bool(true)
array(0) {
}
warning: session_start(): Session ini settings cannot be changed after headers have already been sent
warning: session_start(): Setting option "cache_limiter" failed
warning: session_start(): Session cache limiter cannot be sent after headers have already been sent
bool(false)
int(1)
open,read,close,open,read,close
