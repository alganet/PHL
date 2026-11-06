--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_start() keeps whatever string a handler's create_sid() answers, the empty one too; a non-string is an Error and a throw stands, neither reaching close()
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
class Ids implements SessionHandlerInterface, SessionIdInterface {
    public function __construct(public string $next) {}
    public function open(string $p, string $n): bool { echo "open\n"; return true; }
    public function close(): bool { echo "close\n"; return true; }
    public function read(string $id): string|false { echo "read '$id'\n"; return ''; }
    public function write(string $id, string $d): bool { echo "write '$id'\n"; return true; }
    public function destroy(string $id): bool { return true; }
    public function gc(int $l): int|false { return 0; }
    public function create_sid(): string { echo "create_sid\n"; return $this->next; }
}
foreach (['', 'chosen-1'] as $next) {
    session_set_save_handler(new Ids($next), false);
    var_dump(session_start(), session_id(), session_status());
    session_write_close();
}
class Bad implements SessionHandlerInterface, SessionIdInterface {
    public function open(string $p, string $n): bool { echo "open\n"; return true; }
    public function close(): bool { echo "close\n"; return true; }
    public function read(string $id): string|false { return ''; }
    public function write(string $id, string $d): bool { return true; }
    public function destroy(string $id): bool { return true; }
    public function gc(int $l): int|false { return 0; }
    #[\ReturnTypeWillChange]
    public function create_sid() { echo "create_sid\n"; return 42; }
}
session_id('');
session_set_save_handler(new Bad, false);
try {
    var_dump(session_start());
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
var_dump(session_id(), session_status());
class Throws extends Bad {
    #[\ReturnTypeWillChange]
    public function create_sid() { echo "create_sid\n"; throw new RuntimeException('no id'); }
}
session_set_save_handler(new Throws, false);
try {
    var_dump(session_start());
} catch (Exception $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
var_dump(session_status());
ob_end_flush();
?>
--EXPECT--
open
create_sid
read ''
bool(true)
string(0) ""
int(2)
write ''
close
open
create_sid
read 'chosen-1'
bool(true)
string(8) "chosen-1"
int(2)
write 'chosen-1'
close
open
create_sid
Error: Session id must be a string
string(0) ""
int(1)
open
create_sid
RuntimeException: no id
int(1)
