--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
global imports a variable whose name is a keyword, an operator word or a constant's name
--FILE--
<?php
$new = 'n'; $class = 'c'; $clone = 'cl'; $instanceof = 'i'; $readonly = 'r'; $true = 't'; $null = 'nl'; $and = 'a'; $echo = 'e'; $yield = 'y';
function gkw_read() {
    global $new, $class, $clone, $instanceof, $readonly, $true, $null, $and, $echo, $yield;
    return [$new, $class, $clone, $instanceof, $readonly, $true, $null, $and, $echo, $yield];
}
echo json_encode(gkw_read()), "\n";
function gkw_write() { global $new; $new = 'written'; }
gkw_write();
echo $new, "\n";
function gkw_dyn() { $n = 'clone'; global $$n; return $clone; }
echo gkw_dyn(), "\n";
unset($new, $class, $clone, $instanceof, $readonly, $true, $null, $and, $echo, $yield);
--EXPECT--
["n","c","cl","i","r","t","nl","a","e","y"]
written
cl
