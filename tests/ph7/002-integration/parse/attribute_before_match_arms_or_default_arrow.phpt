--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before a match's arms or a default arm's arrow is named
--FILE--
<?php
foreach ([
    '$x = match ( $this ) #[A] { 1 => 2 } ;',
    '$x = match ( 1 2 ) #[A] { 1 => 2 } ;',
    '$x = match ( 1 ) { default #[A] => 2 } ;',
    '$x = match ( 1 ) { default , #[A] => 2 } ;',
    '$x = match ( 1 ) { default #[A] , => 2 } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $this ) #[A] { 1 => 2 } ;": syntax error, unexpected token "#[", expecting "{" @1
"$x = match ( 1 2 ) #[A] { 1 => 2 } ;": syntax error, unexpected integer "2" @1
"$x = match ( 1 ) { default #[A] => 2 } ;": syntax error, unexpected token "#[", expecting "=>" @1
"$x = match ( 1 ) { default , #[A] => 2 } ;": syntax error, unexpected token "#[", expecting "=>" @1
"$x = match ( 1 ) { default #[A] , => 2 } ;": syntax error, unexpected token "#[", expecting "=>" @1
