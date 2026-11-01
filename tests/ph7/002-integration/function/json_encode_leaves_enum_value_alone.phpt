--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_encode() leaves a backed enum case's value as it was
--FILE--
<?php
enum Level: int { case Low = 1; case High = 9; }
enum Code: string { case Answer = '42'; }
var_dump(json_encode(Level::High));
var_dump(Level::High->value);
var_dump(json_encode(['level' => Level::High, 'list' => [Level::Low]]));
var_dump(json_encode(Level::Low, JSON_PRETTY_PRINT));
var_dump(json_encode(Code::Answer, JSON_NUMERIC_CHECK));
var_dump(Code::Answer->value);
var_dump(json_encode(Code::Answer));
--EXPECT--
string(1) "9"
int(9)
string(22) "{"level":9,"list":[1]}"
string(1) "1"
string(2) "42"
string(2) "42"
string(4) ""42""
