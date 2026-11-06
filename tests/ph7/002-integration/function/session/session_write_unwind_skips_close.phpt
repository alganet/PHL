--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A save handler's write() that throws or exits leaves its unwind pending, so the handler's close() is never called
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
class Store implements SessionHandlerInterface {
    public function __construct(private string $how) {}
    public function open(string $p, string $n): bool { echo "open\n"; return true; }
    public function close(): bool { echo "close\n"; return true; }
    public function read(string $id): string|false { return ''; }
    public function write(string $id, string $d): bool {
        echo "write\n";
        if ($this->how === 'throw') throw new RuntimeException('write refused');
        exit("write exits\n");
    }
    public function destroy(string $id): bool { return true; }
    public function gc(int $l): int|false { return 0; }
}
session_set_save_handler(new Store('throw'), false);
session_start();
try {
    session_write_close();
} catch (RuntimeException $e) {
    echo 'caught: ', $e->getMessage(), "\n";
}
var_dump(session_status());
session_set_save_handler(new Store('exit'), false);
session_start();
session_write_close();
echo "not reached\n";
?>
--EXPECT--
open
write
caught: write refused
int(1)
open
write
write exits
