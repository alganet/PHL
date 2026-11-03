--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class extending a final class is named by its display name
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
final class Sealed {}
$c = new class extends Sealed {};
--EXPECTF--

Fatal error: Class Sealed@anonymous cannot extend final class Sealed in %s on line 3
Stack trace:
#0 {main}
