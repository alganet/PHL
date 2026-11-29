--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class is named whole or by display as php formats it
--FILE--
<?php
$o = new class {};
foreach ([fn() => new ReflectionMethod($o, "zz"), fn() => (new ReflectionClass($o))->getMethod("zz"), fn() => $o()] as $f) { try { $f(); } catch (Throwable $e) { echo bin2hex(substr($e->getMessage(), 0, 30)) === bin2hex(substr($e->getMessage(), 0, 30)) ? str_replace("\0", "<NUL>", preg_replace("~(?<=\\x00).*\\$~U", "PATH$", $e->getMessage())) : "", "\n"; } }
--EXPECT--
Method class@anonymous<NUL>PATH$0::zz() does not exist
Method class@anonymous<NUL>PATH$0::zz() does not exist
Object of type class@anonymous is not callable
