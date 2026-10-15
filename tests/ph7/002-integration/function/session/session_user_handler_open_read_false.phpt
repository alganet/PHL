--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user save handler whose open() or read() answers false fails the session
--DESCRIPTION--
php opens the store first: on false it aborts (close()), warns "Failed to
initialize storage module" and starts nothing, so $_SESSION stays undefined.
A read() that answers false comes after $_SESSION was made, so the start fails
with it empty, after another close(). session_reset() opens and reads again, and
answers true even when the read fails and the session is aborted.
--INI--
session.save_path=
session.use_cookies=0
session.gc_probability=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
class H implements SessionHandlerInterface {
    public $readOk = true; public $openOk = true;
    function open($p, $n): bool { echo "open\n"; return $this->openOk; }
    function close(): bool { echo "close\n"; return true; }
    function read($id): string|false { echo "read\n"; return $this->readOk ? 'a|i:1;' : false; }
    function write($id, $d): bool { echo "write\n"; return true; }
    function destroy($id): bool { echo "destroy\n"; return true; }
    function gc($m): int|false { echo "gc\n"; return 0; }
}
ob_start();
$h = new H;
session_set_save_handler($h);
session_id('fixedid');
$h->openOk = false;
var_dump(session_start(), session_id(), session_status(), isset($_SESSION));
$h->openOk = true; $h->readOk = false;
session_id('fixedid');
var_dump(session_start(), session_id(), session_status(), $_SESSION);
$h->readOk = true;
var_dump(session_start(), $_SESSION);
$h->readOk = false;
var_dump(session_reset(), session_status(), $_SESSION);
echo "end\n";
ob_end_flush();
--EXPECT--
open
close
[2] session_start(): Failed to initialize storage module: user (path: )
bool(false)
string(0) ""
int(1)
bool(false)
open
read
close
[2] session_start(): Failed to read session data: user (path: )
bool(false)
string(0) ""
int(1)
array(0) {
}
open
read
bool(true)
array(1) {
  ["a"]=>
  int(1)
}
open
read
close
[2] session_reset(): Failed to read session data: user (path: )
bool(true)
int(1)
array(0) {
}
end
