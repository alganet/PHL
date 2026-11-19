--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: <dd>, <dt> and <listing> close an open paragraph
--DESCRIPTION--
Like the other block start tags, <dd>, <dt> and <listing> close a <p> that is
open in button scope before they are inserted, so they become its sibling
rather than its child -- with the usual parse error when something else is
still open inside the paragraph.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (str_contains($str, 'tree error')) $errs[] = preg_replace('/^.*tree error (.+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str); return true; });
foreach (["<p><dd>x", "<p><dt>x", "<p><listing>x", "<p><span><dd>", "<dl><dd><p><dt>", "<li><p><dd>", "<button><p><dd>"] as $c) {
  $errs = [];
  $h = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
  echo str_pad(json_encode($c), 24), substr($h, 34, -15), "  ", implode(' | ', $errs), "\n";
}

--EXPECT--
"<p><dd>x"              <body><p></p><dd>x</dd  
"<p><dt>x"              <body><p></p><dt>x</dt  
"<p><listing>x"         <body><p></p><listing>x</listing  
"<p><span><dd>"         <body><p><span></span></p><dd></dd  unexpected-element-in-open-elements-stack 32-33
"<dl><dd><p><dt>"       <body><dl><dd><p></p></dd><dt></dt></dl  
"<li><p><dd>"           <body><li><p></p><dd></dd></li  
"<button><p><dd>"       <body><button><p></p><dd></dd></button  
