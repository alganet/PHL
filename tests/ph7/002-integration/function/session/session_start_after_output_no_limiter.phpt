--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_start() after output with no cookie and no cache limiter starts
--DESCRIPTION--
With session.use_cookies off and an empty session.cache_limiter, a session
has no header to send, so php starts it after output.
--INI--
session.use_cookies=0
session.cache_limiter=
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
session_write_close();
echo implode(",", $h->log), "\n";
--EXPECT--
output
bool(true)
int(2)
bool(false)
array(1) {
  ["a"]=>
  int(1)
}
open,read,write,close
