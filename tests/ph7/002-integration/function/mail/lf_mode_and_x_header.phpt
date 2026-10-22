--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mail.cr_lf_mode=lf ends every line with LF and turns the body's CRLFs into LFs; mail.add_x_header names the script owner and file first; the ini values are what a script reads and cannot set
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip sendmail_path is a POSIX shell command here'); ?>
--INI--
sendmail_path=cat
mail.cr_lf_mode=lf
mail.add_x_header=1
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
foreach (["mail.add_x_header", "mail.cr_lf_mode", "mail.force_extra_parameters", "mail.log", "sendmail_path", "SMTP", "smtp_port"] as $d) {
    echo $d, " = ", var_export(ini_get($d), true), " set: ", var_export(ini_set($d, "x"), true), "\n";
}
flush();
var_dump(mail("t@x", "s", "a\r\nb\nc\r\n", "X: y"));
--EXPECTF--
mail.add_x_header = '1' set: false
mail.cr_lf_mode = 'lf' set: false
mail.force_extra_parameters = '' set: false
mail.log = '' set: false
sendmail_path = 'cat' set: false
SMTP = 'localhost' set: 'localhost'
smtp_port = '25' set: '25'
To: t@x
Subject: s
X-PHP-Originating-Script: %s
X: y

a
b
c

bool(true)
