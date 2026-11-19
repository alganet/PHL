--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports a </template> that closes more than its template
--DESCRIPTION--
`</template>` generates every implied end tag, thoroughly -- the table
sections, rows, cells and captions among them -- and then the template must
be the current node: a <div>, a <b>, a <table> or a <select> still open in it
is template-element-is-not-current-in-head-mode, in php's lexbor. A <p>, a
<li>, an <option> or a row is closed without one.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (str_contains($str, 'tree error')) $errs[] = preg_replace('/^.*tree error (.+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str); return true; });
foreach (["<template><div></template>", "<template><p></template>", "<template><li></template>", "<template><b></template>", "<template><table><tr><td></template>", "<template><rb><rtc></template>", "<template><option></template>", "<head><template><title>t</title><meta></template>", "<template><template></template></template>", "<template><div></div></template>", "<template><tbody><tr></template>", "<template><select><option></template>", "<template><caption></template>"] as $c) {
  $errs = [];
  $h = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
  echo str_pad(json_encode($c), 52), implode(' | ', $errs), "\n";
}

--EXPECT--
"<template><div><\/template>"                       template-element-is-not-current-in-head-mode 39-46
"<template><p><\/template>"                         
"<template><li><\/template>"                        
"<template><b><\/template>"                         template-element-is-not-current-in-head-mode 37-44
"<template><table><tr><td><\/template>"             template-element-is-not-current-in-head-mode 49-56
"<template><rb><rtc><\/template>"                   missing-element-in-open-elements-stack 33-34 | missing-element-in-open-elements-stack 37-39
"<template><option><\/template>"                    
"<head><template><title>t<\/title><meta><\/template>"unexpected-token 23-26
"<template><template><\/template><\/template>"      
"<template><div><\/div><\/template>"                
"<template><tbody><tr><\/template>"                 
"<template><select><option><\/template>"            template-element-is-not-current-in-head-mode 50-57
"<template><caption><\/template>"                   
