--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fatal error while session_start() decodes the store destroys the session before the shutdown functions run, warning "Unknown: Failed to decode session object"
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Store implements SessionHandlerInterface {
    public function open(string $p, string $n): bool { return true; }
    public function close(): bool { return true; }
    public function read(string $id): string|false { return 'before|i:1;obj|O:7:"Missing":0:{}after|i:2;'; }
    public function write(string $id, string $d): bool { echo "write\n"; return true; }
    public function destroy(string $id): bool { return true; }
    public function gc(int $l): int|false { return 0; }
}
register_shutdown_function(function () {
    echo "shutdown sees ";
    var_dump($_SESSION, session_status());
});
session_set_save_handler(new Store, false);
spl_autoload_register(function ($class) {
    // a class whose declaration is a compile-time fatal
    eval('class Missing { public int $p = null; }');
});
session_start();
echo "not reached\n";
?>
--EXPECTF--

Fatal error: Default value for property of type int may not be null. Use the nullable type ?int to allow null default value in %s(%d) : eval()'d code on line 1
Stack trace:
#0 [internal function]: %s
#1 %s(%d): session_start()
#2 {main}

Warning: Unknown: Failed to decode session object. Session has been destroyed in Unknown on line 0
shutdown sees array(0) {
}
int(1)
