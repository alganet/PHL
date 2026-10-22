--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mail() refuses what php refuses before anything runs: header arrays with numeric names, To or Subject, bad names, values with bare CR, LF, CRLF or NUL, wrong types; a string header starting with white space or holding a doubled or stray newline is the "Multiple or malformed newlines" warning; a NUL in $to or the header string is a ValueError
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip sendmail_path is a POSIX shell command here'); ?>
--INI--
sendmail_path=cat
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
foreach ([[1 => "x"], ["To" => "x"], ["subject" => "x"], ["Bad Name" => "x"], ["From" => ["a"]], ["X" => 1], ["X" => ["k" => "v"]], ["X" => [1]], ["X" => "a\nb"], ["X" => "a\rb"], ["X" => "a\r\nb"], ["X" => "a\0b"], ["X:Y" => "z"]] as $h) {
    try { var_dump(mail("t@x", "s", "m", $h)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
foreach (["\r\nX: y", "X: y\r\n\r\nZ: w", "X: y\n\nZ", "X: y\r\n\r\n", " lead"] as $h) {
    var_dump(mail("t@x", "s", "m", $h));
}
try { mail("a\0b", "s", "m"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { mail("a", "s", "m", "X: a\0b"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
TypeError: Header name cannot be numeric, 1 given
ValueError: The additional headers cannot contain the "To" header
ValueError: The additional headers cannot contain the "Subject" header
ValueError: Header name "Bad Name" contains invalid characters
TypeError: Header "from" must be of type string, array given
TypeError: Header "X" must be of type array|string, int given
TypeError: Header "X" must only contain numeric keys, "k" found
TypeError: Header "X" must only contain values of type string, int found
ValueError: Header "X" contains LF character that is not allowed in the header
ValueError: Header "X" contains CR character that is not allowed in the header
ValueError: Header "X" contains CRLF characters that are used as a line separator and are not allowed in the header
ValueError: Header "X" contains NULL character that is not allowed in the header
ValueError: Header name "X:Y" contains invalid characters
warning: mail(): Multiple or malformed newlines found in additional_header
bool(false)
warning: mail(): Multiple or malformed newlines found in additional_header
bool(false)
warning: mail(): Multiple or malformed newlines found in additional_header
bool(false)
To: t@x
Subject: s
X: y

m
bool(true)
warning: mail(): Multiple or malformed newlines found in additional_header
bool(false)
ValueError: mail(): Argument #1 ($to) must not contain any null bytes
ValueError: mail(): Argument #4 ($additional_headers) must not contain any null bytes
