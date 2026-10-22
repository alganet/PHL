--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
is_uploaded_file() and move_uploaded_file() answer false for a path that is not one of the request's uploads, and move nothing
--DESCRIPTION--
php answers both from the request's own list of uploaded files. A path that
is not on that list (here, any path, since no upload arrived) is false, and
the file stays where it is. Both are path functions: a NUL byte is a
ValueError. Neither existed here, so code that calls them (an upload object's
move() method) ended in an undefined-function fatal.
--FILE--
<?php
$f = __FILE__;
var_dump(is_uploaded_file($f), move_uploaded_file($f, $f . '.moved'), file_exists($f . '.moved'), file_exists($f));
var_dump(is_uploaded_file(''), move_uploaded_file('', ''));
foreach ([fn() => is_uploaded_file("a\0b"), fn() => move_uploaded_file("a\0", 'b'), fn() => move_uploaded_file('a', "b\0c"),
          fn() => is_uploaded_file(), fn() => move_uploaded_file([], 'x')] as $fn) {
    try { $fn(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo new ReflectionFunction('is_uploaded_file'), new ReflectionFunction('move_uploaded_file');
echo (new ReflectionFunction('move_uploaded_file'))->getExtensionName(), "\n";
?>
--EXPECT--
bool(false)
bool(false)
bool(false)
bool(true)
bool(false)
bool(false)
ValueError: is_uploaded_file(): Argument #1 ($filename) must not contain any null bytes
ValueError: move_uploaded_file(): Argument #1 ($from) must not contain any null bytes
ValueError: move_uploaded_file(): Argument #2 ($to) must not contain any null bytes
ArgumentCountError: is_uploaded_file() expects exactly 1 argument, 0 given
TypeError: move_uploaded_file(): Argument #1 ($from) must be of type string, array given
Function [ <internal:standard> function is_uploaded_file ] {

  - Parameters [1] {
    Parameter #0 [ <required> string $filename ]
  }
  - Return [ bool ]
}
Function [ <internal:standard> function move_uploaded_file ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $from ]
    Parameter #1 [ <required> string $to ]
  }
  - Return [ bool ]
}
standard
