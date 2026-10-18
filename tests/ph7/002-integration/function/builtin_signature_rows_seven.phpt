--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Seven builtins export the rows php declares; setlocale() screens its own locales
--SKIPIF--
<?php if (!extension_loaded("mbstring")) echo "skip needs ext/mbstring"; ?>
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
// The export rows of seven functions as php declares them -- the extension
// three of them belong to, socket_set_timeout()'s 8.5 deprecation, the
// INFO_ALL / PHP_BINARY_READ defaults by name, setlocale()'s untyped
// parameters (its body screens them), mb_detect_order()/mb_list_encodings().
var_dump(mb_detect_order(), mb_detect_order('UTF-8'), mb_detect_order(['ASCII', 'UTF-8']), mb_detect_order());
try { var_dump(mb_detect_order(new stdClass)); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump(is_array(mb_list_encodings()), in_array("UTF-8", mb_list_encodings()));
var_dump(setlocale(LC_ALL, 'C'), setlocale(LC_ALL, ['nope', 'C']), setlocale(LC_ALL, 'nope', 'C'), setlocale(LC_ALL, 0));
try { var_dump(setlocale(LC_ALL, new stdClass)); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump(highlight_string('<?php 1;', true) !== '');
$f = fopen("php://memory", "r"); var_dump(socket_set_timeout($f, 1));
$e = new ReflectionExtension('standard'); $fn = array_keys($e->getFunctions());
foreach (['getrusage', 'setlocale', 'stream_socket_enable_crypto'] as $n) { $i = array_search($n, $fn); echo $n, ' ', $fn[$i - 1], ' ', $fn[$i + 1], "\n"; }
echo new ReflectionFunction('phpinfo'), new ReflectionFunction('socket_read');
try { setlocale(LC_ALL, "zz", new stdClass); } catch (Throwable $e) { echo $e->getMessage(), "\n"; }
try { setlocale(LC_ALL, [], fopen("php://memory","r")); } catch (Throwable $e) { echo $e->getMessage(), "\n"; }
class TS { function __toString(): string { return 'C'; } }
var_dump(setlocale(LC_ALL, new TS));
--EXPECTF--
array(2) {
  [0]=>
  string(5) "ASCII"
  [1]=>
  string(5) "UTF-8"
}
bool(true)
bool(true)
array(2) {
  [0]=>
  string(5) "ASCII"
  [1]=>
  string(5) "UTF-8"
}
TypeError: mb_detect_order(): Argument #1 ($encoding) must be of type array|string|null, stdClass given
bool(true)
bool(true)
string(1) "C"
string(1) "C"
string(1) "C"
string(1) "C"
TypeError: setlocale(): Argument #2 ($locales) must be of type array|string|null, stdClass given
bool(true)

Deprecated: Function socket_set_timeout() is deprecated since 8.5, use stream_set_timeout() instead in %s on line 12
bool(false)
getrusage gettimeofday pack
setlocale strip_tags parse_str
stream_socket_enable_crypto stream_socket_sendto stream_socket_shutdown
Function [ <internal:standard> function phpinfo ] {

  - Parameters [1] {
    Parameter #0 [ <optional> int $flags = INFO_ALL ]
  }
  - Return [ true ]
}
Function [ <internal:sockets> function socket_read ] {

  - Parameters [3] {
    Parameter #0 [ <required> Socket $socket ]
    Parameter #1 [ <required> int $length ]
    Parameter #2 [ <optional> int $mode = PHP_BINARY_READ ]
  }
  - Return [ string|false ]
}
setlocale(): Argument #3 must be of type array|string|null, stdClass given
setlocale(): Argument #3 must be of type array|string|null, resource given
string(1) "C"
