--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A cast or unary operator binds tighter than instanceof, logical not looser
--FILE--
<?php
class Shape {}
$shape = new Shape();
$number = 3;

var_dump((object) [] instanceof stdClass);
var_dump(!(object) [] instanceof stdClass);
var_dump((array) $shape instanceof Shape);
var_dump(-$number instanceof Shape);
var_dump(~$number instanceof Shape);
var_dump(@$shape instanceof Shape);
var_dump(!$shape instanceof Shape);
var_dump((bool) $shape instanceof Shape);
var_dump(clone $shape instanceof Shape);
--EXPECT--
bool(true)
bool(false)
bool(false)
bool(false)
bool(false)
bool(true)
bool(false)
bool(false)
bool(true)
