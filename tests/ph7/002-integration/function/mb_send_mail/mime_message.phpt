--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_send_mail(): the subject as encoded words (indented for "Subject: [PHP-jp nnnnnnnn]"), the body in the language's mail charset and transfer encoding -- BASE64 in 76-column lines for neutral and uni, 8bit ISO-8859-1 for English -- and MIME-Version, Content-Type and Content-Transfer-Encoding added unless the headers carry them; an unknown charset or transfer encoding is php's warning
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip sendmail_path is a POSIX shell command here'); ?>
--INI--
sendmail_path=cat
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
function send_it(...$a) { flush(); var_dump(mb_send_mail(...$a)); flush(); }
send_it("to@x", "Caf\xc3\xa9 subject", "Body caf\xc3\xa9");
send_it("to@x", "plain", "plain body");
send_it("to@x", "s", str_repeat("long line \xc3\xa9 ", 20));
send_it("to@x", "s", "b", "From: me@x\r\nContent-Type: text/html; charset=ISO-8859-1\r\nContent-Transfer-Encoding: 8bit");
send_it("to@x", "s", "b", ["Content-Type" => "text/plain; charset=bogus", "Content-Transfer-Encoding" => "quoted-printable"]);
send_it("to@x", "s", "b", "MIME-Version: 2.0\r\n");
send_it("to@x", "s", "b", "X-A: 1\r\n continued\r\nX-B: 2\n");
mb_language('English');
send_it("to@x", "Caf\xc3\xa9", "Caf\xc3\xa9 body");
mb_language('uni');
send_it("to@x", str_repeat("Sub\xc3\xa9 ", 30), "x");
mb_language('neutral');
send_it("to@x", "s", "b", "Content-Type: text/plain;  charset=\"UTF-8\"");
send_it("to@x", "s", "b", "Content-Transfer-Encoding: BASE64");
send_it("to@x", "s", "b", "Content-Transfer-Encoding: 7bit");
--EXPECT--
To: to@x
Subject: =?UTF-8?B?Q2Fmw6kgc3ViamVjdA==?=
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

Qm9keSBjYWbDqQ==
bool(true)
To: to@x
Subject: plain
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

cGxhaW4gYm9keQ==
bool(true)
To: to@x
Subject: s
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

bG9uZyBsaW5lIMOpIGxvbmcgbGluZSDDqSBsb25nIGxpbmUgw6kgbG9uZyBsaW5lIMOpIGxvbmcg
bGluZSDDqSBsb25nIGxpbmUgw6kgbG9uZyBsaW5lIMOpIGxvbmcgbGluZSDDqSBsb25nIGxpbmUg
w6kgbG9uZyBsaW5lIMOpIGxvbmcgbGluZSDDqSBsb25nIGxpbmUgw6kgbG9uZyBsaW5lIMOpIGxv
bmcgbGluZSDDqSBsb25nIGxpbmUgw6kgbG9uZyBsaW5lIMOpIGxvbmcgbGluZSDDqSBsb25nIGxp
bmUgw6kgbG9uZyBsaW5lIMOpIGxvbmcgbGluZSDDqSA=
bool(true)
To: to@x
Subject: s
From: me@x
Content-Type: text/html; charset=ISO-8859-1
Content-Transfer-Encoding: 8bit
MIME-Version: 1.0

b
bool(true)
warning: mb_send_mail(): Unsupported charset "bogus" - will be regarded as ascii
warning: mb_send_mail(): Unsupported transfer encoding "quoted-printable" - will be regarded as 8bit
To: to@x
Subject: s
Content-Type: text/plain; charset=bogus
Content-Transfer-Encoding: quoted-printable
MIME-Version: 1.0

b
bool(true)
To: to@x
Subject: s
MIME-Version: 2.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

Yg==
bool(true)
To: to@x
Subject: s
X-A: 1
 continued
X-B: 2
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

Yg==
bool(true)
To: to@x
Subject: =?ISO-8859-1?Q?Caf=E9?=
MIME-Version: 1.0
Content-Type: text/plain; charset=ISO-8859-1
Content-Transfer-Encoding: 8bit

Café body
bool(true)
To: to@x
Subject: =?UTF-8?B?U3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kg?=
 =?UTF-8?B?U3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Vi?=
 =?UTF-8?B?w6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kg?=
 =?UTF-8?B?U3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Viw6kgU3Vi?=
 =?UTF-8?B?w6kgU3Viw6kgU3Viw6kgU3Viw6kg?=
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: BASE64

eA==
bool(true)
To: to@x
Subject: s
Content-Type: text/plain;  charset="UTF-8"
MIME-Version: 1.0
Content-Transfer-Encoding: BASE64

Yg==
bool(true)
To: to@x
Subject: s
Content-Transfer-Encoding: BASE64
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8

Yg==
bool(true)
To: to@x
Subject: s
Content-Transfer-Encoding: 7bit
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8

b
bool(true)
