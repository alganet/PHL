--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named by-reference argument that skips an optional parameter binds on a native method and constructor
--FILE--
<?php
use Uri\WhatWg\Url;

Url::parse(' https://example.com', errors: $parseErrors);
var_dump(count($parseErrors), $parseErrors[0]->type->name);

$url = new Url("https://x/\ty", softErrors: $ctorErrors);
var_dump(count($ctorErrors));

$base = new Url('https://example.com/a/');
$base->resolve(" b", softErrors: $resolveErrors);
var_dump(count($resolveErrors));

$callable = [Url::class, 'parse'];
$callable(' https://example.com', errors: $dynamicErrors);
var_dump(count($dynamicErrors));
--EXPECT--
int(1)
string(14) "InvalidUrlUnit"
int(1)
int(1)
int(1)
