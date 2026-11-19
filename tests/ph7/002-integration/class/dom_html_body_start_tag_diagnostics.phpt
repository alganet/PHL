--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports the start tags the body refuses as php's lexbor does
--DESCRIPTION--
The body's rules call a parse error, unexpected-token, on a start tag they
drop or rewrite: a <head>, a <frame>, any <frameset>, table furniture with no
table open, a second <form> while one is open outside a template, a <button>
with one in scope, an <image>. A <select> or <input> with a select in scope
is an error whose id lexbor's name table lacks, so php prints "unknown error".
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (.+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<head>", "<frame>", "<frameset>", "<div><frameset>", "x<frameset>", "<caption>", "<col>", "<colgroup>",
          "<tbody>", "<td>", "<th>", "<thead>", "<tfoot>", "<tr>", "<form><form>", "<form></form><form>",
          "<template><form><form>", "<image>", "<button><button>", "<div><button><div><button>",
          "<select><select>", "<select><input>", "<select><textarea>", "<math><mi>x</mi></math><frame>"];
foreach ($cases as $c) {
    $errs = [];
    Dom\HTMLDocument::createFromString("<!doctype html><body>$c");
    echo str_pad(json_encode($c), 34), implode(' | ', $errs), "\n";
}

--EXPECT--
"<head>"                          unexpected-token 23-26
"<frame>"                         unexpected-token 23-27
"<frameset>"                      unexpected-token 23-30
"<div><frameset>"                 unexpected-token 28-35
"x<frameset>"                     unexpected-token 24-31
"<caption>"                       unexpected-token 23-29
"<col>"                           unexpected-token 23-25
"<colgroup>"                      unexpected-token 23-30
"<tbody>"                         unexpected-token 23-27
"<td>"                            unexpected-token 23-24
"<th>"                            unexpected-token 23-24
"<thead>"                         unexpected-token 23-27
"<tfoot>"                         unexpected-token 23-27
"<tr>"                            unexpected-token 23-24
"<form><form>"                    unexpected-token 29-32
"<form><\/form><form>"            
"<template><form><form>"          
"<image>"                         unexpected-token 23-27
"<button><button>"                unexpected-token 31-36
"<div><button><div><button>"      unexpected-token 41-46
"<select><select>"                unknown error 31-36
"<select><input>"                 unknown error 31-35
"<select><textarea>"              
"<math><mi>x<\/mi><\/math><frame>"unexpected-token 46-50
