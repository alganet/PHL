--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom querySelectorAll(): :lexbor-contains() parses lexbor's grammar and, as php's matcher has no case for it, matches nothing
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<p>needle</p><div>x</div>', LIBXML_NOERROR);
foreach ([':lexbor-contains("needle")', ':lexbor-contains(needle)', ':lexbor-contains( "needle" i )', ':lexbor-contains("a" I)', 'p:lexbor-contains("x")',
  ':lexbor-contains()', ':lexbor-contains("a" b)', ':lexbor-contains(1)', ':lexbor-contains("a", "b")', ':not(:lexbor-contains("x"))', ':LEXBOR-CONTAINS("x")',
  ':lexbor-contains'] as $s) {
  try { echo "$s => ", $d->querySelectorAll($s)->length, "\n"; } catch (Throwable $e) { echo "$s => ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
--EXPECT--
:lexbor-contains("needle") => 0
:lexbor-contains(needle) => 0
:lexbor-contains( "needle" i ) => 0
:lexbor-contains("a" I) => 0
p:lexbor-contains("x") => 0
:lexbor-contains() => :lexbor-contains() => DOMException: Invalid selector (Selectors. Unexpected token: END)
:lexbor-contains("a" b) => :lexbor-contains("a" b) => DOMException: Invalid selector (Selectors. Unexpected token: b)
:lexbor-contains(1) => :lexbor-contains(1) => DOMException: Invalid selector (Selectors. Unexpected token: 1)
:lexbor-contains("a", "b") => :lexbor-contains("a", "b") => DOMException: Invalid selector (Selectors. Unexpected token: ,)
:not(:lexbor-contains("x")) => 5
:LEXBOR-CONTAINS("x") => 0
:lexbor-contains => :lexbor-contains => DOMException: Invalid selector (Selectors. Unexpected token: lexbor-contains)
