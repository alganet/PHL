--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
password_verify() checks a bcrypt hash the way crypt() makes it
--FILE--
<?php
$h = crypt('secret', '$2y$04$abcdefghijklmnopqrstuu');
echo $h, "\n";
$alt = $h; $alt[28] = 'v';   // same 2 high bits as 'u'? non-canonical salt tail
var_dump(password_verify('secret', $h), password_verify('secret', $alt), crypt('secret', $alt));
$x = crypt("\xa3", '$2x$04$abcdefghijklmnopqrstuu'); var_dump(password_verify("\xa3", $x));
$a = crypt("\xff\xff\xa3", '$2a$04$abcdefghijklmnopqrstuu'); var_dump(password_verify("\xff\xff\xa3", $a), password_verify("\xff\xff\xa3", substr_replace($a, 'y', 2, 1)));
$h = crypt('a', '$2y$04$abcdefghijklmnopqrstuu');
var_dump(password_verify("a\0b", $h), password_verify("a", $h), password_verify("a\0", $h));
--EXPECT--
$2y$04$abcdefghijklmnopqrstuu2r9OfJnfCsdneAXAGHnS4UpFFP8WIrW
bool(true)
bool(false)
string(60) "$2y$04$abcdefghijklmnopqrstuu2r9OfJnfCsdneAXAGHnS4UpFFP8WIrW"
bool(true)
bool(true)
bool(false)
bool(true)
bool(true)
bool(true)
