--TEST--
A container shorter than its declared count warns "Unexpected end of serialized data" in every reader
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--EXTENSIONS--
session
--INI--
display_errors=1
log_errors=0
html_errors=0
session.gc_probability=0
--FILE--
<?php
// php's parser warns about a container that declares more entries than it holds,
// whichever reader called it, and the offset is where it stopped.
ini_set('session.use_cookies', '0');
ini_set('session.cache_limiter', '');
ini_set('session.save_handler', 'files');
ini_set('session.save_path', sys_get_temp_dir());
session_start();
var_dump(session_decode('x|a:2:{i:0;i:1;}'));
session_destroy();
unserialize('O:8:"stdClass":1:{}');
try {
    (new ArrayObject)->unserialize('x:i:1;O:8:"stdClass":1:{};m:a:0:{}');
} catch (Exception $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
try {
    (new SplObjectStorage)->unserialize('x:i:1;O:8:"stdClass":1:{};m:a:0:{}');
} catch (Exception $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
?>
--EXPECTF--

Warning: session_decode(): Unexpected end of serialized data in %s on line %d

Warning: session_decode(): Failed to decode session object. Session has been destroyed in %s on line %d
bool(false)

Warning: session_destroy(): Trying to destroy uninitialized session in %s on line %d

Warning: unserialize(): Unexpected end of serialized data in %s on line %d

Warning: unserialize(): Error at offset 18 of 19 bytes in %s on line %d

Warning: ArrayObject::unserialize(): Unexpected end of serialized data in %s on line %d
UnexpectedValueException: Error at offset 24 of 34 bytes

Warning: SplObjectStorage::unserialize(): Unexpected end of serialized data in %s on line %d
UnexpectedValueException: Error at offset 24 of 34 bytes
