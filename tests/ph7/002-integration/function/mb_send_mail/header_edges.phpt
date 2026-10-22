--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_send_mail(): empty and ASCII subjects pass through, bad input bytes and characters the charset cannot hold become "?", 7bit turns every high byte into "?", header names are matched case-insensitively and a charset parameter is optional; the array header rules are mail()'s
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip sendmail_path is a POSIX shell command here'); ?>
--INI--
sendmail_path=cat
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
function send_it(...$a) { flush(); try { var_dump(mb_send_mail(...$a)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } flush(); }
send_it("to@x", "", "");
send_it("to@x", "  spaced", "x");
send_it("to@x", "a_b", "x");
send_it("to@x", "s", "bad \xff utf8 \xc3", ["Content-Type" => "text/plain", "X" => ["a", "b"]]);
send_it("to@x", "s", "high \xc3\xa9 bytes", "Content-Transfer-Encoding: 7bit");
send_it("to@x", "s", "high \xc3\xa9 bytes", "Content-Transfer-Encoding: binary");
send_it("to@x", "s", "x", "Content-Type: text/plain; format=flowed");
send_it("to@x", "s", "x", "Content-Type: text/plain; charset=latin1");
send_it("to@x", "s", "\xe2\x82\xac euro", "Content-Type: text/plain; charset=ISO-8859-1");
send_it("to@x", "s", "x", "content-type:text/plain;charset=utf-8\r\nCONTENT-TRANSFER-ENCODING:8BIT");
send_it("to@x", "s", "x", ["To" => "y"]);
send_it("a\0b", "s", "x");
send_it("to@x", "s", "x", [], null);
send_it("to@x", "s", "x", [], "-oi");
mb_internal_encoding("ISO-8859-1");
send_it("to@x", "caf\xe9", "caf\xe9 body");
mb_internal_encoding("UTF-8");
--EXPECT--
To: to@x
Subject: 
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64


bool(true)
To: to@x
Subject:   spaced
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

eA==
bool(true)
To: to@x
Subject: =?UTF-8?B?YV9i?=
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

eA==
bool(true)
To: to@x
Subject: s
Content-Type: text/plain
X: a
X: b
MIME-Version: 1.0
Content-Transfer-Encoding: BASE64

YmFkID8gdXRmOCA/
bool(true)
To: to@x
Subject: s
Content-Transfer-Encoding: 7bit
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8

high ?? bytes
bool(true)
To: to@x
Subject: s
Content-Transfer-Encoding: binary
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8

high é bytes
bool(true)
To: to@x
Subject: s
Content-Type: text/plain; format=flowed
MIME-Version: 1.0
Content-Transfer-Encoding: BASE64

eA==
bool(true)
To: to@x
Subject: s
Content-Type: text/plain; charset=latin1
MIME-Version: 1.0
Content-Transfer-Encoding: BASE64

eA==
bool(true)
To: to@x
Subject: s
Content-Type: text/plain; charset=ISO-8859-1
MIME-Version: 1.0
Content-Transfer-Encoding: BASE64

PyBldXJv
bool(true)
To: to@x
Subject: s
content-type:text/plain;charset=utf-8
CONTENT-TRANSFER-ENCODING:8BIT
MIME-Version: 1.0

x
bool(true)
ValueError: The additional headers cannot contain the "To" header
ValueError: mb_send_mail(): Argument #1 ($to) must not contain any null bytes
To: to@x
Subject: s
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

eA==
bool(true)
cat: invalid option -- 'o'
Try 'cat --help' for more information.
warning: mb_send_mail(): Sendmail exited with non-zero exit code 1
bool(false)
To: to@x
Subject: =?UTF-8?B?Y2Fmw6k=?=
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

Y2Fmw6kgYm9keQ==
bool(true)
