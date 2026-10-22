--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mail() writes To, Subject, the extra headers, a blank line and the body to the sendmail_path command, CRLF-ended; $to and $subject lose trailing space and turn control characters into spaces except a folded line; string headers are right-trimmed only, an array of headers is built in its order, a list value repeating the header
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip sendmail_path is a POSIX shell command here'); ?>
--INI--
sendmail_path=cat
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
flush();
var_dump(mail("a@b.c", "Hello", "Line1\nLine2")); flush();
var_dump(mail("one@x,\r\n two@x  \n", "Sub\tj\x01ect \r\n folded ", "x", "From: me@x\r\nReply-To: r@x  \n ")); flush();
var_dump(mail("t@x", "s", "m", ["From" => "me@x", "X-List" => ["a", "b"], "Cc" => "c@x", "X-Fold" => "a\r\n b", "X-Lf-Fold" => "a\n\tb"])); flush();
var_dump(mail("", "", "")); flush();
--EXPECT--
To: a@b.c
Subject: Hello

Line1
Line2
bool(true)
To: one@x,
 two@x
Subject: Sub j ect 
 folded
From: me@x
Reply-To: r@x

x
bool(true)
To: t@x
Subject: s
From: me@x
X-List: a
X-List: b
Cc: c@x
X-Fold: a
 b
X-Lf-Fold: a
	b

m
bool(true)
To: 
Subject: 


bool(true)
