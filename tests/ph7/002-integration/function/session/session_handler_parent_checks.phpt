--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SessionHandler's methods need an active session, a store to delegate to and (but for open and create_sid) a parent that was opened; a handler's open() already sees the session active
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-parent-' . getmypid();
@mkdir($dir);
session_save_path($dir);
function t($l, $f) {
    try { var_dump($f()); } catch (Error $e) { echo "$l: ", get_class($e), ': ', $e->getMessage(), "\n"; }
}
// no session at all
$h = new SessionHandler;
t('open', fn() => $h->open($dir, 'x'));
t('read', fn() => $h->read('abc'));
t('create_sid', fn() => strlen($h->create_sid()));
// a files session, but session.save_handler never changed: no store to delegate to
session_start();
t('default open', fn() => $h->open($dir, 'x'));
session_write_close();
class Logged extends SessionHandler {
    public function open(string $path, string $name): bool {
        echo 'open sees status ', session_status(), "\n";
        return parent::open($path, $name);
    }
    public function read(string $id): string|false { echo "read\n"; return parent::read($id); }
    public function write(string $id, string $data): bool { echo "write $data\n"; return parent::write($id, $data); }
    public function close(): bool { echo "close\n"; return parent::close(); }
}
session_set_save_handler(new Logged, false);
session_start();
$_SESSION['k'] = 1;
t('read while open', fn() => (new SessionHandler)->read(session_id()));
session_write_close();
session_start();
var_dump($_SESSION);
$id = session_id();
// a parent that was never opened, in an active session
class Lazy extends SessionHandler {
    public function open(string $path, string $name): bool { return true; }
}
session_write_close();
session_set_save_handler(new Lazy, false);
session_start();
t('lazy read', fn() => (new SessionHandler)->read($id));
t('lazy close', fn() => (new SessionHandler)->close());
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
ob_end_flush();
?>
--EXPECTF--
open: Error: Session is not active
read: Error: Session is not active
create_sid: Error: Session is not active
default open: Error: Cannot call default session handler
open sees status 2
read
string(0) ""
write k|i:1;
close
open sees status 2
read
array(1) {
  ["k"]=>
  int(1)
}
write k|i:1;
close

Warning: SessionHandler::read(): Parent session handler is not open in %s on line %d

Warning: SessionHandler::close(): Parent session handler is not open in %s on line %d

Warning: session_start(): Failed to read session data: user (path: %s) in %s on line %d
lazy read: Error: Session is not active
lazy close: Error: Session is not active
