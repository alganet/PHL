--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
gethostbyname(), gethostbynamel() and gethostbyaddr() ask the resolver
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Linux') die('skip /etc/hosts answers'); ?>
--FILE--
<?php
// php's host-name lookups go to the C library's resolver. A forward lookup that
// fails is no diagnostic -- gethostbyname() answers the name unchanged and
// gethostbynamel() false -- a name past 255 bytes is refused before asking, and
// a reverse lookup of something that is no address warns.
var_dump(gethostbyname('localhost'), gethostbyname('127.0.0.1'), gethostbyname('no-such-host.invalid'));
var_dump(strlen(gethostbyname(str_repeat('a', 256))));
var_dump(gethostbynamel('localhost'), gethostbynamel('no-such-host.invalid'), gethostbynamel(str_repeat('a', 256)));
var_dump(gethostbyaddr('127.0.0.1'), gethostbyaddr('not an address'));
try { gethostbyname("a\0b"); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
--EXPECTF--
string(9) "127.0.0.1"
string(9) "127.0.0.1"
string(20) "no-such-host.invalid"
PHP Warning:  gethostbyname(): Host name cannot be longer than 255 characters in %s on line 7
int(256)
PHP Warning:  gethostbynamel(): Host name cannot be longer than 255 characters in %s on line 8
array(1) {
  [0]=>
  string(9) "127.0.0.1"
}
bool(false)
bool(false)
PHP Warning:  gethostbyaddr(): Address is not a valid IPv4 or IPv6 address in %s on line 9
string(9) "localhost"
bool(false)
gethostbyname(): Argument #1 ($hostname) must not contain any null bytes
