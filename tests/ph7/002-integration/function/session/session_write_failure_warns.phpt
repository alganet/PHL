--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user save handler whose write() or updateTimestamp() answers false is warned about, naming the class and the call; at shutdown through the session_write_close() session_set_save_handler() queued
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-wfail-' . getmypid();
@mkdir($dir);
session_save_path($dir);
class Refusing implements SessionHandlerInterface, SessionUpdateTimestampHandlerInterface {
    public function open(string $p, string $n): bool { return true; }
    public function close(): bool { return true; }
    public function read(string $id): string|false { return 'k|i:1;'; }
    public function write(string $id, string $d): bool { echo "write\n"; return false; }
    public function destroy(string $id): bool { return true; }
    public function gc(int $l): int|false { return 0; }
    public function validateId(string $id): bool { return true; }
    public function updateTimestamp(string $id, string $d): bool { echo "updateTimestamp\n"; return false; }
}
session_set_save_handler(new Refusing, false);
session_id('abc');
session_start();
$_SESSION['k'] = 2;
session_write_close();          // changed: write() refuses
session_start();
session_write_close();          // unchanged (lazy_write): updateTimestamp() refuses
session_set_save_handler(new Refusing);   // registers session_write_close() for shutdown
session_start();
$_SESSION['k'] = 3;
echo "end of script\n";
rmdir($dir);
ob_end_flush();
?>
--EXPECTF--
write

Warning: session_write_close(): Failed to write session data using user defined save handler. (session.save_path: %s, handler: Refusing::write) in %s on line %d
updateTimestamp

Warning: session_write_close(): Failed to write session data using user defined save handler. (session.save_path: %s, handler: Refusing::updateTimestamp) in %s on line %d
end of script
write

Warning: session_write_close(): Failed to write session data using user defined save handler. (session.save_path: %s, handler: Refusing::write) in Unknown on line 0
